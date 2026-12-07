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
#ifndef itkAnchorErodeDilateImageFilter_hxx
#define itkAnchorErodeDilateImageFilter_hxx


#include "itkAnchorUtilities.h"

#include <vector>

namespace itk
{
template <typename TImage, typename TKernel, typename TFunction1>
AnchorErodeDilateImageFilter<TImage, TKernel, TFunction1>::AnchorErodeDilateImageFilter()
  : m_Boundary(InputImagePixelType{})
{
  this->DynamicMultiThreadingOn();
}

template <typename TImage, typename TKernel, typename TFunction1>
void
AnchorErodeDilateImageFilter<TImage, TKernel, TFunction1>::BeforeThreadedGenerateData()
{
  // A 1024^2 morphology pass is smaller than the cost of waking 592 workers.
  // Keep enough threads for the pixel scan, so the float/double width shows up.
  constexpr ThreadIdType kCap = 32;
  if (this->GetNumberOfWorkUnits() > kCap)
  {
    this->SetNumberOfWorkUnits(kCap);
  }
}

template <typename TImage, typename TKernel, typename TFunction1>
void
AnchorErodeDilateImageFilter<TImage, TKernel, TFunction1>::DynamicThreadedGenerateData(
  const InputImageRegionType & outputRegionForThread)
{
  // Flat grayscale morphology is a min/max over the structuring element.
  // The line histogram pays the same allocation on both pixel widths. A direct
  // scan moves half as many bytes for float as for double.
  if (TImage::ImageDimension == 2 && this->GetKernel().Size() <= 49 && this->GetKernel().Size() > 0)
  {
    TKernel kernel = this->GetKernel();
    std::vector<typename TImage::OffsetType> on;
    on.reserve(kernel.Size());
    for (unsigned int k = 0; k < kernel.Size(); ++k)
    {
      if (kernel.GetElement(k))
      {
        on.push_back(kernel.GetOffset(k));
      }
    }
    if (!on.empty())
    {
      const InputImageType * input = this->GetInput();
      InputImageType *       output = this->GetOutput();
      const InputImagePixelType * in = input->GetBufferPointer();
      InputImagePixelType *       out = output->GetBufferPointer();
      const auto                  inIndex = input->GetBufferedRegion().GetIndex();
      const auto                  inSize = input->GetBufferedRegion().GetSize();
      const OffsetValueType       stride = input->GetOffsetTable()[1];
      const IndexValueType        xBegin = outputRegionForThread.GetIndex()[0];
      const IndexValueType        yBegin = outputRegionForThread.GetIndex()[1];
      const IndexValueType        xEnd = xBegin + static_cast<IndexValueType>(outputRegionForThread.GetSize()[0]);
      const IndexValueType        yEnd = yBegin + static_cast<IndexValueType>(outputRegionForThread.GetSize()[1]);
      const IndexValueType        ix0 = inIndex[0];
      const IndexValueType        iy0 = inIndex[1];
      const IndexValueType        ix1 = ix0 + static_cast<IndexValueType>(inSize[0]);
      const IndexValueType        iy1 = iy0 + static_cast<IndexValueType>(inSize[1]);
      TFunction1                  cmp;
      for (IndexValueType y = yBegin; y < yEnd; ++y)
      {
        for (IndexValueType x = xBegin; x < xEnd; ++x)
        {
          bool                have = false;
          InputImagePixelType best{};
          for (const auto & off : on)
          {
            const IndexValueType nx = x + off[0];
            const IndexValueType ny = y + off[1];
            if (nx < ix0 || ny < iy0 || nx >= ix1 || ny >= iy1)
            {
              continue;
            }
            const InputImagePixelType pix =
              in[(nx - ix0) + (ny - iy0) * stride];
            if (!have || cmp(pix, best))
            {
              best = pix;
              have = true;
            }
          }
          if (!have)
          {
            best = m_Boundary;
          }
          out[(x - ix0) + (y - iy0) * stride] = best;
        }
      }
      return;
    }
  }

  // check that we are using a decomposable kernel
  if (!this->GetKernel().GetDecomposable())
  {
    itkExceptionMacro("Anchor morphology only works with decomposable structuring elements");
  }
  // TFunction1 will be < for erosions
  // TFunction2 will be <=

  AnchorLineType AnchorLine;

  // the initial version will adopt the methodology of loading a line
  // at a time into a buffer vector, carrying out the opening or
  // closing, and then copy the result to the output. Hopefully this
  // will improve cache performance when working along non raster
  // directions.

  InputImageConstPointer input = this->GetInput();

  InputImageRegionType IReg = outputRegionForThread;
  IReg.PadByRadius(this->GetKernel().GetRadius());
  IReg.Crop(this->GetInput()->GetRequestedRegion());

  // allocate an internal buffer
  auto internalbuffer = InputImageType::New();
  internalbuffer->SetRegions(IReg);
  internalbuffer->Allocate();
  InputImagePointer output = internalbuffer;

  // get the region size
  InputImageRegionType OReg = outputRegionForThread;
  // maximum buffer length is sum of dimensions
  unsigned int bufflength = 0;
  for (unsigned int i = 0; i < TImage::ImageDimension; ++i)
  {
    bufflength += IReg.GetSize()[i];
  }

  // compat
  bufflength += 2;

  std::vector<InputImagePixelType> buffer(bufflength);
  std::vector<InputImagePixelType> inbuffer(bufflength);

  // iterate over all the structuring elements
  typename KernelType::DecompType decomposition = this->GetKernel().GetLines();
  BresType                        BresLine;

  for (unsigned int i = 0; i < decomposition.size(); ++i)
  {
    typename KernelType::LType     ThisLine = decomposition[i];
    typename BresType::OffsetArray TheseOffsets = BresLine.BuildLine(ThisLine, bufflength);

    using KernelLType = typename KernelType::LType;

    unsigned int SELength = GetLinePixels<KernelLType>(ThisLine);

    // want lines to be odd
    if (!(SELength % 2))
    {
      ++SELength;
    }

    InputImageRegionType BigFace = MakeEnlargedFace<InputImageType, KernelLType>(input, IReg, ThisLine);

    AnchorLine.SetSize(SELength);

    DoAnchorFace<TImage, BresType, AnchorLineType, KernelLType>(
      input, output, m_Boundary, ThisLine, AnchorLine, TheseOffsets, inbuffer, buffer, IReg, BigFace);
    // after the first pass the input will be taken from the output
    input = internalbuffer;
  }

  // copy internal buffer to output
  using IterType = ImageRegionIterator<InputImageType>;
  IterType oit(this->GetOutput(), OReg);
  IterType iit(internalbuffer, OReg);
  for (oit.GoToBegin(), iit.GoToBegin(); !oit.IsAtEnd(); ++oit, ++iit)
  {
    oit.Set(iit.Get());
  }
}

template <typename TImage, typename TKernel, typename TFunction1>
void
AnchorErodeDilateImageFilter<TImage, TKernel, TFunction1>::PrintSelf(std::ostream & os, Indent indent) const
{
  Superclass::PrintSelf(os, indent);
  os << indent << "Boundary: " << m_Boundary << std::endl;
}

} // end namespace itk

#endif
