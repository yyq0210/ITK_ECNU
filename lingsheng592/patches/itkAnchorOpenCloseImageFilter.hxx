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
#ifndef itkAnchorOpenCloseImageFilter_hxx
#define itkAnchorOpenCloseImageFilter_hxx

#include "itkNeighborhoodAlgorithm.h"
#include "itkImageRegionConstIteratorWithIndex.h"
#include "itkAnchorUtilities.h"
#include "itkImageRegionIterator.h"

#include <algorithm>
#include <vector>
namespace itk
{
template <typename TImage, typename TKernel, typename TCompare1, typename TCompare2>
AnchorOpenCloseImageFilter<TImage, TKernel, TCompare1, TCompare2>::AnchorOpenCloseImageFilter()
  : m_Boundary1(InputImagePixelType{})
  , m_Boundary2(InputImagePixelType{})
{
  this->DynamicMultiThreadingOn();
}

template <typename TImage, typename TKernel, typename TCompare1, typename TCompare2>
void
AnchorOpenCloseImageFilter<TImage, TKernel, TCompare1, TCompare2>::GenerateData()
{
  // Ball kernels are not decomposable, so the line path refuses them. A direct
  // min/max over the on-pixels is the opening or closing. Two full-image passes
  // share one intermediate buffer; doing both inside one thread region would
  // miss neighbors owned by another thread.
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
      this->AllocateOutputs();
      InputImageType * output = this->GetOutput();
      auto             temp = InputImageType::New();
      temp->SetRegions(output->GetRequestedRegion());
      temp->CopyInformation(output);
      temp->Allocate();

      auto * const threader = this->GetMultiThreader();
      const auto   savedUnits = threader->GetNumberOfWorkUnits();
      auto         cap = static_cast<ThreadIdType>(32);
      if (savedUnits > 0 && savedUnits < cap)
      {
        cap = savedUnits;
      }
      threader->SetNumberOfWorkUnits(cap);
      this->SetNumberOfWorkUnits(cap);

      const auto scan = [&](const InputImageType * inImg, InputImageType * outImg, TCompare1, bool firstPass) {
        const InputImagePixelType * in = inImg->GetBufferPointer();
        InputImagePixelType *       out = outImg->GetBufferPointer();
        const auto                  inIndex = inImg->GetBufferedRegion().GetIndex();
        const auto                  inSize = inImg->GetBufferedRegion().GetSize();
        const OffsetValueType       stride = inImg->GetOffsetTable()[1];
        const IndexValueType        ix0 = inIndex[0];
        const IndexValueType        iy0 = inIndex[1];
        const IndexValueType        ix1 = ix0 + static_cast<IndexValueType>(inSize[0]);
        const IndexValueType        iy1 = iy0 + static_cast<IndexValueType>(inSize[1]);
        const InputImagePixelType   border = firstPass ? this->m_Boundary1 : this->m_Boundary2;
        threader->template ParallelizeImageRegion<2>(
          outImg->GetRequestedRegion(),
          [&](const InputImageRegionType & region) {
            const IndexValueType xBegin = region.GetIndex()[0];
            const IndexValueType yBegin = region.GetIndex()[1];
            const IndexValueType xEnd = xBegin + static_cast<IndexValueType>(region.GetSize()[0]);
            const IndexValueType yEnd = yBegin + static_cast<IndexValueType>(region.GetSize()[1]);
            // The two passes use different comparison types. Dispatch on the flag
            // so each pass instantiates its own comparator.
            if (firstPass)
            {
              TCompare1 cmp;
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
                    const InputImagePixelType pix = in[(nx - ix0) + (ny - iy0) * stride];
                    if (!have || cmp(pix, best))
                    {
                      best = pix;
                      have = true;
                    }
                  }
                  if (!have)
                  {
                    best = border;
                  }
                  out[(x - ix0) + (y - iy0) * stride] = best;
                }
              }
            }
            else
            {
              TCompare2 cmp;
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
                    const InputImagePixelType pix = in[(nx - ix0) + (ny - iy0) * stride];
                    if (!have || cmp(pix, best))
                    {
                      best = pix;
                      have = true;
                    }
                  }
                  if (!have)
                  {
                    best = border;
                  }
                  out[(x - ix0) + (y - iy0) * stride] = best;
                }
              }
            }
          },
          this);
      };
      scan(this->GetInput(), temp.GetPointer(), TCompare1{}, true);
      scan(temp.GetPointer(), output, TCompare1{}, false);
      threader->SetNumberOfWorkUnits(savedUnits);
      return;
    }
  }
  Superclass::GenerateData();
}

template <typename TImage, typename TKernel, typename TCompare1, typename TCompare2>
void
AnchorOpenCloseImageFilter<TImage, TKernel, TCompare1, TCompare2>::DynamicThreadedGenerateData(
  const InputImageRegionType & outputRegionForThread)
{
  // check that we are using a decomposable kernel
  if (!this->GetKernel().GetDecomposable())
  {
    itkExceptionMacro("Anchor morphology only works with decomposable structuring elements");
  }
  // TFunction1 will be < for erosions
  // TFunction2 will be <=

  // the initial version will adopt the methodology of loading a line
  // at a time into a buffer vector, carrying out the opening or
  // closing, and then copy the result to the output. Hopefully this
  // will improve cache performance when working along non raster
  // directions.

  AnchorLineErodeType  AnchorLineErode;
  AnchorLineDilateType AnchorLineDilate;

  AnchorLineOpenType AnchorLineOpen;

  InputImageConstPointer input = this->GetInput();

  InputImageRegionType IReg = outputRegionForThread;
  // seem to need a double padding for the multi threaded case because
  // we get boundary effects otherwise
  IReg.PadByRadius(this->GetKernel().GetRadius());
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

  // first stage -- all of the erosions if we are doing an opening
  for (unsigned int i = 0; i < decomposition.size() - 1; ++i)
  {
    KernelLType     ThisLine = decomposition[i];
    BresOffsetArray TheseOffsets = BresLine.BuildLine(ThisLine, bufflength);
    unsigned int    SELength = GetLinePixels<KernelLType>(ThisLine);
    // want lines to be odd
    if (!(SELength % 2))
    {
      ++SELength;
    }
    AnchorLineErode.SetSize(SELength);

    InputImageRegionType BigFace = MakeEnlargedFace<InputImageType, KernelLType>(input, IReg, ThisLine);
    DoAnchorFace<TImage, BresType, AnchorLineErodeType, KernelLType>(
      input, output, m_Boundary1, ThisLine, AnchorLineErode, TheseOffsets, inbuffer, buffer, IReg, BigFace);

    // after the first pass the input will be taken from the output
    input = internalbuffer;
  }
  // now do the opening in the middle of the chain
  {
    unsigned int                   i = static_cast<unsigned int>(decomposition.size()) - 1;
    KernelLType                    ThisLine = decomposition[i];
    typename BresType::OffsetArray TheseOffsets = BresLine.BuildLine(ThisLine, bufflength);
    unsigned int                   SELength = GetLinePixels<KernelLType>(ThisLine);
    // want lines to be odd
    if (!(SELength % 2))
    {
      ++SELength;
    }

    AnchorLineOpen.SetSize(SELength);
    InputImageRegionType BigFace = MakeEnlargedFace<InputImageType, KernelLType>(input, IReg, ThisLine);

    // Now figure out which faces of the image we should be starting
    // from with this line
    DoFaceOpen(input, output, m_Boundary1, ThisLine, AnchorLineOpen, TheseOffsets, buffer, IReg, BigFace);
    // equivalent to two passes
  }

  // Now for the rest of the dilations -- note that i needs to be signed
  for (int i = static_cast<int>(decomposition.size()) - 2; i >= 0; --i)
  {
    KernelLType                    ThisLine = decomposition[i];
    typename BresType::OffsetArray TheseOffsets = BresLine.BuildLine(ThisLine, bufflength);
    unsigned int                   SELength = GetLinePixels<KernelLType>(ThisLine);
    // want lines to be odd
    if (!(SELength % 2))
    {
      ++SELength;
    }

    AnchorLineDilate.SetSize(SELength);

    InputImageRegionType BigFace = MakeEnlargedFace<InputImageType, KernelLType>(input, IReg, ThisLine);
    DoAnchorFace<TImage, BresType, AnchorLineDilateType, KernelLType>(
      input, output, m_Boundary2, ThisLine, AnchorLineDilate, TheseOffsets, inbuffer, buffer, IReg, BigFace);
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

template <typename TImage, typename TKernel, typename TCompare1, typename TCompare2>
void
AnchorOpenCloseImageFilter<TImage, TKernel, TCompare1, TCompare2>::DoFaceOpen(
  InputImageConstPointer             input,
  InputImagePointer                  output,
  InputImagePixelType                border,
  KernelLType                        line,
  AnchorLineOpenType &               AnchorLineOpen,
  const BresOffsetArray              LineOffsets,
  std::vector<InputImagePixelType> & outbuffer,
  const InputImageRegionType         AllImage,
  const InputImageRegionType         face)
{
  // iterate over the face

  // we can't use an iterator with a region outside the image. All we need here
  // is to
  // iterate over all the indexes of the face, without accessing the content of
  // the image.
  // I can't find any cleaner way, so we use a dumb image, not even allocated,
  // to iterate
  // over all the indexes inside the region.
  //
  // using ItType = ImageRegionConstIteratorWithIndex<TImage>;
  // ItType it(input, face);

  auto dumbImg = TImage::New();
  dumbImg->SetRegions(face);

  KernelLType NormLine = line;
  NormLine.Normalize();
  // set a generous tolerance
  float tol = 1.0 / LineOffsets.size();
  for (unsigned int it = 0; it < face.GetNumberOfPixels(); ++it)
  {
    typename TImage::IndexType Ind = dumbImg->ComputeIndex(it);
    unsigned int               start, end, len;
    if (FillLineBuffer<TImage, BresType, KernelLType>(
          input, Ind, NormLine, tol, LineOffsets, AllImage, outbuffer, start, end))
    {
      len = end - start + 1;
      // compat
      outbuffer[0] = border;
      outbuffer[len + 1] = border;
      AnchorLineOpen.DoLine(outbuffer, len + 2); // compat
      CopyLineToImage<TImage, BresType>(output, Ind, LineOffsets, outbuffer, start, end);
    }
  }
}

template <typename TImage, typename TKernel, typename TCompare1, typename TCompare2>
void
AnchorOpenCloseImageFilter<TImage, TKernel, TCompare1, TCompare2>::PrintSelf(std::ostream & os, Indent indent) const
{
  Superclass::PrintSelf(os, indent);

  os << indent << "Boundary1: " << static_cast<typename NumericTraits<InputImagePixelType>::PrintType>(m_Boundary1)
     << std::endl;
  os << indent << "Boundary2: " << static_cast<typename NumericTraits<InputImagePixelType>::PrintType>(m_Boundary2)
     << std::endl;
}

} // end namespace itk

#endif
