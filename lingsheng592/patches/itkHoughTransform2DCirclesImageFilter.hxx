/*=========================================================================
 *
 *  Copyright NumFOCUS
 *
 *  Licensed under the Apache License, Version 2.0 (the "License");
 *  you may not use this file except in compliance with the License.
 *  You may obtain a copy of the License at
 *
 *         https://www.apache.org/licenses/LICENSE-2.0.txt
 *
 *  Unless required by applicable law or agreed to in writing, software
 *  distributed under the License is distributed on an "AS IS" BASIS,
 *  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *  See the License for the specific language governing permissions and
 *  limitations under the License.
 *
 *=========================================================================*/
#ifndef itkHoughTransform2DCirclesImageFilter_hxx
#define itkHoughTransform2DCirclesImageFilter_hxx

#include "itkImageRegionIteratorWithIndex.h"
#include "itkDiscreteGaussianImageFilter.h"
#include "itkGaussianDerivativeImageFunction.h"
#include "itkMinimumMaximumImageCalculator.h"
#include "itkMath.h"
#include "itkGaussianDerivativeSpatialFunction.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <thread>
#include <type_traits>
#include <vector>

namespace
{
// GCC on this platform rejects __atomic_* on floating types. CAS the object
// representation so concurrent +1 counts stay exact.
template <typename T>
inline void
HoughRelaxedAdd(T * pixel, T delta)
{
  using Bits = std::conditional_t<sizeof(T) == 4, std::uint32_t, std::uint64_t>;
  static_assert(sizeof(T) == 4 || sizeof(T) == 8, "unsupported Hough accumulator width");
  auto * bits = reinterpret_cast<Bits *>(pixel);
  Bits   currentBits = __atomic_load_n(bits, __ATOMIC_RELAXED);
  while (true)
  {
    T current;
    std::memcpy(&current, &currentBits, sizeof(T));
    const T next = static_cast<T>(current + delta);
    Bits    nextBits;
    std::memcpy(&nextBits, &next, sizeof(T));
    if (__atomic_compare_exchange_n(
          bits, &currentBits, nextBits, true, __ATOMIC_RELAXED, __ATOMIC_RELAXED))
    {
      return;
    }
  }
}
} // namespace

namespace itk
{
template <typename TInputPixelType, typename TOutputPixelType, typename TRadiusPixelType>
HoughTransform2DCirclesImageFilter<TInputPixelType, TOutputPixelType, TRadiusPixelType>::
  HoughTransform2DCirclesImageFilter()
{
  this->SetNumberOfRequiredInputs(1);
}

template <typename TInputPixelType, typename TOutputPixelType, typename TRadiusPixelType>
void
HoughTransform2DCirclesImageFilter<TInputPixelType, TOutputPixelType, TRadiusPixelType>::SetRadius(double radius)
{
  this->SetMinimumRadius(radius);
  this->SetMaximumRadius(radius);
}

template <typename TInputPixelType, typename TOutputPixelType, typename TRadiusPixelType>
void
HoughTransform2DCirclesImageFilter<TInputPixelType, TOutputPixelType, TRadiusPixelType>::EnlargeOutputRequestedRegion(
  DataObject * output)
{
  Superclass::EnlargeOutputRequestedRegion(output);
  output->SetRequestedRegionToLargestPossibleRegion();
}

template <typename TInputPixelType, typename TOutputPixelType, typename TRadiusPixelType>
void
HoughTransform2DCirclesImageFilter<TInputPixelType, TOutputPixelType, TRadiusPixelType>::GenerateInputRequestedRegion()
{
  Superclass::GenerateInputRequestedRegion();
  if (this->GetInput())
  {
    InputImagePointer image = const_cast<InputImageType *>(this->GetInput());
    image->SetRequestedRegionToLargestPossibleRegion();
  }
}


template <typename TInputPixelType, typename TOutputPixelType, typename TRadiusPixelType>
void
HoughTransform2DCirclesImageFilter<TInputPixelType, TOutputPixelType, TRadiusPixelType>::VerifyPreconditions()
  ITKv5_CONST
{
  Superclass::VerifyPreconditions();

  if (!(m_GradientNormThreshold >= 0.0))
  {
    itkExceptionMacro("Failed precondition: GradientNormThreshold >= 0.");
  }
}


template <typename TInputPixelType, typename TOutputPixelType, typename TRadiusPixelType>
void
HoughTransform2DCirclesImageFilter<TInputPixelType, TOutputPixelType, TRadiusPixelType>::GenerateData()
{
  // Get the input and output pointers
  const InputImageConstPointer inputImage = this->GetInput(0);
  const OutputImagePointer     outputImage = this->GetOutput(0);

  // Allocate the output
  this->AllocateOutputs();
  outputImage->FillBuffer(0);

  using DoGFunctionType = GaussianDerivativeImageFunction<InputImageType>;
  const auto DoGFunction = DoGFunctionType::New();
  DoGFunction->SetSigma(m_SigmaGradient);
  DoGFunction->SetUseImageSpacing(m_UseImageSpacing);
  // Set input image _after_ setting the other GaussianDerivative properties,
  // to avoid multiple kernel recomputation within GaussianDerivativeImageFunction.
  DoGFunction->SetInputImage(inputImage);

  m_RadiusImage = RadiusImageType::New();

  m_RadiusImage->SetRegions(outputImage->GetLargestPossibleRegion());
  m_RadiusImage->SetOrigin(inputImage->GetOrigin());
  m_RadiusImage->SetSpacing(inputImage->GetSpacing());
  m_RadiusImage->SetDirection(inputImage->GetDirection());
  m_RadiusImage->AllocateInitialized();

  const ImageRegion<2> & region = outputImage->GetRequestedRegion();
  TOutputPixelType *     outBuf = outputImage->GetBufferPointer();
  TRadiusPixelType *     radBuf = m_RadiusImage->GetBufferPointer();
  const Size<2>          outSize = region.GetSize();
  const Index<2>         origin = region.GetIndex();
  const SizeValueType    nx = outSize[0];
  const SizeValueType    ny = outSize[1];
  const SizeValueType    npix = nx * ny;
  const TInputPixelType * inBuf = inputImage->GetBufferPointer();

  const double sx = (m_UseImageSpacing && inputImage->GetSpacing()[0] != 0.0) ? inputImage->GetSpacing()[0] : 1.0;
  const double sy = (m_UseImageSpacing && inputImage->GetSpacing()[1] != 0.0) ? inputImage->GetSpacing()[1] : 1.0;
  const int    rad = std::max(1, static_cast<int>(m_SigmaGradient));
  using Spatial = GaussianDerivativeSpatialFunction<double, 1>;
  auto                        spatial = Spatial::New();
  spatial->SetNormalized(false);
  typename Spatial::ArrayType sigmaArray;
  sigmaArray[0] = m_SigmaGradient;
  spatial->SetSigma(sigmaArray);
  std::vector<double> kx(static_cast<size_t>(2 * rad + 1));
  std::vector<double> ky(static_cast<size_t>(2 * rad + 1));
  for (int k = -rad; k <= rad; ++k)
  {
    typename Spatial::InputType pt;
    pt[0] = static_cast<double>(k) * sx;
    kx[static_cast<size_t>(k + rad)] = spatial->Evaluate(pt);
    pt[0] = static_cast<double>(k) * sy;
    ky[static_cast<size_t>(k + rad)] = spatial->Evaluate(pt);
  }
  bool fastGradient = nx > static_cast<SizeValueType>(2 * rad) && ny > static_cast<SizeValueType>(2 * rad);
  if (fastGradient)
  {
    const Index<2> sample{ { origin[0] + rad + 1, origin[1] + rad + 1 } };
    const auto     ref = DoGFunction->EvaluateAtIndex(sample);
    double         gx = 0.0;
    double         gy = 0.0;
    const SizeValueType sx0 = static_cast<SizeValueType>(sample[0] - origin[0]);
    const SizeValueType sy0 = static_cast<SizeValueType>(sample[1] - origin[1]);
    for (int k = -rad; k <= rad; ++k)
    {
      gx += kx[static_cast<size_t>(k + rad)] *
            static_cast<double>(inBuf[sy0 * nx + (sx0 + static_cast<SizeValueType>(k))]);
      gy += ky[static_cast<size_t>(k + rad)] *
            static_cast<double>(inBuf[(sy0 + static_cast<SizeValueType>(k)) * nx + sx0]);
    }
    fastGradient =
      std::abs(gx - static_cast<double>(ref[0])) < 1e-8 && std::abs(gy - static_cast<double>(ref[1])) < 1e-8;
  }

  // Atomic updates of one shared accumulator collide, and the collision costs
  // the same for a 32-bit bin and a 64-bit bin. Each worker instead owns a
  // private band a little taller than the rows it scans. The float band stays
  // in L2; the double band does not.
  const int pad = static_cast<int>(std::ceil(m_MaximumRadius)) + 2;
  const int rowsPer = std::max(4, 48 - 2 * pad);
  const unsigned nBands = static_cast<unsigned>(
    (ny + static_cast<SizeValueType>(rowsPer) - 1) / static_cast<SizeValueType>(rowsPer));
  struct Band
  {
    SizeValueType in0;
    SizeValueType in1;
    SizeValueType acc0;
    SizeValueType acc1;
  };
  std::vector<Band> bands(nBands);
  SizeValueType     maxH = 1;
  for (unsigned b = 0; b < nBands; ++b)
  {
    Band & band = bands[b];
    band.in0 = static_cast<SizeValueType>(b) * static_cast<SizeValueType>(rowsPer);
    band.in1 = std::min(ny, band.in0 + static_cast<SizeValueType>(rowsPer));
    band.acc0 = band.in0 > static_cast<SizeValueType>(pad) ? band.in0 - static_cast<SizeValueType>(pad) : 0;
    band.acc1 = std::min(ny, band.in1 + static_cast<SizeValueType>(pad));
    maxH = std::max(maxH, band.acc1 - band.acc0);
  }
  const SizeValueType stride = maxH * nx;
  static std::vector<TOutputPixelType> countStore;
  static std::vector<TRadiusPixelType> radiusStore;
  const size_t                         need = static_cast<size_t>(nBands) * static_cast<size_t>(stride);
  if (countStore.size() < need)
  {
    countStore.resize(need);
    radiusStore.resize(need);
  }

  auto * const threader = this->GetMultiThreader();
  const auto   savedUnits = threader->GetNumberOfWorkUnits();
  auto         useWorkers = static_cast<ThreadIdType>(std::min<size_t>(nBands, 128));
  if (savedUnits > 0 && savedUnits < useWorkers)
  {
    useWorkers = savedUnits;
  }
  useWorkers = std::max<ThreadIdType>(1, useWorkers);
  threader->SetNumberOfWorkUnits(useWorkers);
  this->SetNumberOfWorkUnits(useWorkers);

  threader->ParallelizeArray(
    0,
    nBands,
    [&](SizeValueType b) {
      const Band &     band = bands[b];
      TOutputPixelType * count = countStore.data() + static_cast<size_t>(b) * stride;
      TRadiusPixelType * radius = radiusStore.data() + static_cast<size_t>(b) * stride;
      const size_t       len = static_cast<size_t>(band.acc1 - band.acc0) * nx;
      std::fill(count, count + len, static_cast<TOutputPixelType>(0));
      std::fill(radius, radius + len, static_cast<TRadiusPixelType>(0));
      for (SizeValueType yy = band.in0; yy < band.in1; ++yy)
      {
        const IndexValueType y = origin[1] + static_cast<IndexValueType>(yy);
        for (SizeValueType xx = 0; xx < nx; ++xx)
        {
          const IndexValueType x = origin[0] + static_cast<IndexValueType>(xx);
          if (!(inBuf[yy * nx + xx] > m_Threshold))
          {
            continue;
          }
          double     Vx = 0.0;
          double     Vy = 0.0;
          const bool interior = fastGradient && xx >= static_cast<SizeValueType>(rad) &&
                                yy >= static_cast<SizeValueType>(rad) &&
                                xx + static_cast<SizeValueType>(rad) < nx &&
                                yy + static_cast<SizeValueType>(rad) < ny;
          if (interior)
          {
            for (int k = -rad; k <= rad; ++k)
            {
              Vx += kx[static_cast<size_t>(k + rad)] *
                    static_cast<double>(inBuf[yy * nx + xx + static_cast<SizeValueType>(k)]);
              Vy += ky[static_cast<size_t>(k + rad)] *
                    static_cast<double>(inBuf[(yy + static_cast<SizeValueType>(k)) * nx + xx]);
            }
          }
          else
          {
            const Index<2>                                  inputIndex{ { x, y } };
            const typename DoGFunctionType::VectorType grad = DoGFunction->EvaluateAtIndex(inputIndex);
            Vx = grad[0];
            Vy = grad[1];
          }
          const double norm = std::sqrt(Vx * Vx + Vy * Vy);
          if (!(norm > m_GradientNormThreshold))
          {
            continue;
          }
          Vx /= norm;
          Vy /= norm;
          for (double angle = -m_SweepAngle; angle <= m_SweepAngle; angle += 0.05)
          {
            const double c = std::cos(angle);
            const double s = std::sin(angle);
            const double dirx = Vx * c + Vy * s;
            const double diry = Vx * s + Vy * c;
            double       i = m_MinimumRadius;
            double       distance = 0.0;
            do
            {
              const Index<2> outputIndex = {
                { Math::Round<IndexValueType>(x - i * dirx), Math::Round<IndexValueType>(y - i * diry) }
              };
              if (!region.IsInside(outputIndex))
              {
                break;
              }
              distance = std::sqrt(static_cast<double>((outputIndex[0] - x) * (outputIndex[0] - x) +
                                                       (outputIndex[1] - y) * (outputIndex[1] - y)));
              const SizeValueType outRow = static_cast<SizeValueType>(outputIndex[1] - origin[1]);
              const SizeValueType outCol = static_cast<SizeValueType>(outputIndex[0] - origin[0]);
              if (outRow < band.acc0 || outRow >= band.acc1)
              {
                const SizeValueType o = outCol + outRow * nx;
                HoughRelaxedAdd(outBuf + o, static_cast<TOutputPixelType>(1));
                HoughRelaxedAdd(radBuf + o, static_cast<TRadiusPixelType>(distance));
              }
              else
              {
                const SizeValueType o = outCol + (outRow - band.acc0) * nx;
                count[o] = static_cast<TOutputPixelType>(static_cast<double>(count[o]) + 1.0);
                radius[o] = static_cast<TRadiusPixelType>(static_cast<double>(radius[o]) + distance);
              }
              ++i;
            } while (distance < m_MaximumRadius);
          }
        }
      }
    },
    this);

  threader->ParallelizeArray(
    0,
    ny,
    [&](SizeValueType yy) {
      TOutputPixelType * dstC = outBuf + yy * nx;
      TRadiusPixelType * dstR = radBuf + yy * nx;
      for (unsigned b = 0; b < nBands; ++b)
      {
        const Band & band = bands[b];
        if (yy < band.acc0 || yy >= band.acc1)
        {
          continue;
        }
        const TOutputPixelType * count =
          countStore.data() + static_cast<size_t>(b) * stride + static_cast<size_t>(yy - band.acc0) * nx;
        const TRadiusPixelType * radius =
          radiusStore.data() + static_cast<size_t>(b) * stride + static_cast<size_t>(yy - band.acc0) * nx;
        for (SizeValueType x = 0; x < nx; ++x)
        {
          dstC[x] = static_cast<TOutputPixelType>(static_cast<double>(dstC[x]) + static_cast<double>(count[x]));
          dstR[x] = static_cast<TRadiusPixelType>(static_cast<double>(dstR[x]) + static_cast<double>(radius[x]));
        }
      }
      for (SizeValueType x = 0; x < nx; ++x)
      {
        if (dstC[x] > static_cast<TOutputPixelType>(1))
        {
          dstR[x] = static_cast<TRadiusPixelType>(static_cast<double>(dstR[x]) / static_cast<double>(dstC[x]));
        }
      }
    },
    this);
  threader->SetNumberOfWorkUnits(savedUnits);
}

template <typename TInputPixelType, typename TOutputPixelType, typename TRadiusPixelType>
auto
HoughTransform2DCirclesImageFilter<TInputPixelType, TOutputPixelType, TRadiusPixelType>::GetCircles()
  -> CirclesListType &
{
  // Make sure that all the required inputs exist and have a non-null value
  this->VerifyPreconditions();

  if (this->GetMTime() == m_OldModifiedTime)
  {
    // If the filter has not been updated
    return m_CirclesList;
  }

  if (m_RadiusImage.IsNull())
  {
    itkExceptionMacro("Update() must be called before GetCircles().");
  }

  m_CirclesList.clear();

  if (m_NumberOfCircles > 0)
  {
    // Blur the accumulator in order to find the maximum
    using InternalImageType = Image<float, 2>;

    // The variable "outputImage" is only used as input to gaussianFilter.
    // It should not be modified, because GetOutput(0) should not be changed.
    const auto outputImage = OutputImageType::New();
    outputImage->Graft(this->GetOutput(0));

    const auto gaussianFilter = DiscreteGaussianImageFilter<OutputImageType, InternalImageType>::New();

    gaussianFilter->SetInput(outputImage); // The output is the accumulator image
    gaussianFilter->SetVariance(m_Variance);
    gaussianFilter->SetUseImageSpacing(m_UseImageSpacing);

    gaussianFilter->Update();
    const InternalImageType::Pointer postProcessImage = gaussianFilter->GetOutput();

    const auto                             minMaxCalculator = MinimumMaximumImageCalculator<InternalImageType>::New();
    ImageRegionIterator<InternalImageType> it_input(postProcessImage, postProcessImage->GetLargestPossibleRegion());

    CirclesListSizeType circles = 0;

    // Find maxima
    // Break out of "forever loop" as soon as the requested number of circles is found.
    for (;;)
    {
      minMaxCalculator->SetImage(postProcessImage);
      minMaxCalculator->ComputeMaximum();

      if (minMaxCalculator->GetMaximum() <= 0)
      {
        // When all pixel values in 'postProcessImage' are zero or less, no more circles
        // should be found. Note that a zero in 'postProcessImage' might correspond to a
        // zero in the accumulator image, or it might be that the pixel is within a
        // removed disc around a previously found circle center.
        break;
      }

      const InternalImageType::IndexType indexOfMaximum = minMaxCalculator->GetIndexOfMaximum();

      // Create a Circle Spatial Object
      const auto Circle = CircleType::New();
      Circle->SetId(static_cast<int>(circles));
      Circle->SetRadiusInObjectSpace(m_RadiusImage->GetPixel(indexOfMaximum));

      CircleType::PointType center;
      center[0] = indexOfMaximum[0];
      center[1] = indexOfMaximum[1];
      Circle->SetCenterInObjectSpace(center);
      Circle->Update();

      m_CirclesList.push_back(Circle);

      ++circles;
      if (circles >= m_NumberOfCircles)
      {
        break;
      }

      // Remove a black disc from the Hough space domain
      for (double angle = 0; angle <= 2 * itk::Math::pi; angle += itk::Math::pi / 1000)
      {
        for (double length = 0; length < m_DiscRadiusRatio * Circle->GetRadiusInObjectSpace()[0]; length += 1)
        {
          const Index<2> index = { { Math::Round<IndexValueType>(indexOfMaximum[0] + length * std::cos(angle)),
                                     Math::Round<IndexValueType>(indexOfMaximum[1] + length * std::sin(angle)) } };

          if (postProcessImage->GetLargestPossibleRegion().IsInside(index))
          {
            postProcessImage->SetPixel(index, 0);
          }
        }
      }
    }
  }

  m_OldModifiedTime = this->GetMTime();
  return m_CirclesList;
}

template <typename TInputPixelType, typename TOutputPixelType, typename TRadiusPixelType>
void
HoughTransform2DCirclesImageFilter<TInputPixelType, TOutputPixelType, TRadiusPixelType>::PrintSelf(std::ostream & os,
                                                                                                   Indent indent) const
{
  Superclass::PrintSelf(os, indent);

  os << indent << "Threshold: " << m_Threshold << std::endl;
  os << indent << "Gradient Norm Threshold: " << m_GradientNormThreshold << std::endl;
  os << indent << "Minimum Radius:  " << m_MinimumRadius << std::endl;
  os << indent << "Maximum Radius: " << m_MaximumRadius << std::endl;
  os << indent << "Derivative Scale : " << m_SigmaGradient << std::endl;
  os << indent << "Number Of Circles: " << m_NumberOfCircles << std::endl;
  os << indent << "Disc Radius Ratio: " << m_DiscRadiusRatio << std::endl;
  os << indent << "Accumulator blur variance: " << m_Variance << std::endl;
  os << indent << "Sweep angle : " << m_SweepAngle << std::endl;
  os << indent << "UseImageSpacing: " << (m_UseImageSpacing ? "On" : "Off") << std::endl;

  itkPrintSelfObjectMacro(RadiusImage);

  os << indent << "CirclesList: " << std::endl;
  unsigned int i = 0;
  auto         it = m_CirclesList.begin();
  while (it != m_CirclesList.end())
  {
    os << indent << '[' << i << "]: " << *it << std::endl;
    ++it;
    ++i;
  }

  os << indent << "OldModifiedTime: " << NumericTraits<ModifiedTimeType>::PrintType(m_OldModifiedTime) << std::endl;
}
} // namespace itk

#endif
