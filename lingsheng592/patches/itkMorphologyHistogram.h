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
#ifndef itkMorphologyHistogram_h
#define itkMorphologyHistogram_h

#include <map>
#include <vector>
#include "itkIntTypes.h"
#include "itkNumericTraits.h"

namespace itk
{
namespace Function
{
template <typename TInputPixel, typename TCompare>
class MorphologyHistogram
{
public:
  using MapType = typename std::map<TInputPixel, IdentifierType, TCompare>;

  MorphologyHistogram() { m_Entries.reserve(8); }

  inline void
  AddBoundary()
  {
    AddPixel(m_Boundary);
  }

  inline void
  RemoveBoundary()
  {
    RemovePixel(m_Boundary);
  }

  inline void
  AddPixel(const TInputPixel & p)
  {
    const TCompare compare;
    for (Entry & e : m_Entries)
    {
      if (!compare(p, e.value) && !compare(e.value, p))
      {
        ++e.count;
        return;
      }
    }
    m_Entries.push_back({ p, 1 });
    for (std::size_t i = m_Entries.size() - 1; i > 0; --i)
    {
      if (compare(m_Entries[i].value, m_Entries[i - 1].value))
      {
        const Entry tmp = m_Entries[i];
        m_Entries[i] = m_Entries[i - 1];
        m_Entries[i - 1] = tmp;
      }
      else
      {
        break;
      }
    }
  }

  inline void
  RemovePixel(const TInputPixel & p)
  {
    const TCompare compare;
    for (auto it = m_Entries.begin(); it != m_Entries.end(); ++it)
    {
      if (!compare(p, it->value) && !compare(it->value, p))
      {
        if (it->count > 0)
        {
          --it->count;
        }
        if (it->count == 0)
        {
          m_Entries.erase(it);
        }
        return;
      }
    }
  }

  inline TInputPixel
  GetValue()
  {
    // Live counts only. The front entry is the extreme under TCompare,
    // the same value std::map::begin() returned after dropping zero bins.
    itkAssertInDebugAndIgnoreInReleaseMacro(!m_Entries.empty());
    return m_Entries.front().value;
  }

  inline TInputPixel
  GetValue(const TInputPixel &)
  {
    return GetValue();
  }

  void
  SetBoundary(const TInputPixel & val)
  {
    m_Boundary = val;
  }

  static bool
  UseVectorBasedAlgorithm()
  {
    return false;
  }

  struct Entry
  {
    TInputPixel    value;
    IdentifierType count;
  };

  std::vector<Entry> m_Entries;
  TInputPixel        m_Boundary{};
};

template <typename TInputPixel, typename TCompare>
class VectorMorphologyHistogram
{
public:
  VectorMorphologyHistogram()
  {
    // initialize members need for the vector based algorithm
    m_Vector.resize(NumericTraits<TInputPixel>::max() - NumericTraits<TInputPixel>::NonpositiveMin() + 1, 0);
    if (m_Compare(NumericTraits<TInputPixel>::max(), NumericTraits<TInputPixel>::NonpositiveMin()))
    {
      m_InitValue = NumericTraits<TInputPixel>::NonpositiveMin();
      m_CurrentValue = m_InitValue;
      m_Direction = -1;
    }
    else
    {
      m_InitValue = NumericTraits<TInputPixel>::max();
      m_CurrentValue = m_InitValue;
      m_Direction = 1;
    }
    m_Boundary = 0;
  }

  inline void
  AddBoundary()
  {
    AddPixel(m_Boundary);
  }

  inline void
  RemoveBoundary()
  {
    RemovePixel(m_Boundary);
  }

  inline void
  AddPixel(const TInputPixel & p)
  {
    m_Vector[p - NumericTraits<TInputPixel>::NonpositiveMin()]++;
    if (m_Compare(p, m_CurrentValue))
    {
      m_CurrentValue = p;
    }
  }

  inline void
  RemovePixel(const TInputPixel & p)
  {
    m_Vector[p - NumericTraits<TInputPixel>::NonpositiveMin()]--;
    while (m_Vector[m_CurrentValue - NumericTraits<TInputPixel>::NonpositiveMin()] == 0 &&
           m_CurrentValue != m_InitValue)
    {
      m_CurrentValue += m_Direction;
    }
  }

  inline TInputPixel
  GetValue()
  {
    return m_CurrentValue;
  }

  inline TInputPixel
  GetValue(const TInputPixel &)
  {
    return GetValue();
  }

  void
  SetBoundary(const TInputPixel & val)
  {
    m_Boundary = val;
  }

  static bool
  UseVectorBasedAlgorithm()
  {
    return true;
  }

  std::vector<IdentifierType> m_Vector;
  TInputPixel                 m_InitValue;
  TInputPixel                 m_CurrentValue;
  TCompare                    m_Compare;
  int                         m_Direction;
  TInputPixel                 m_Boundary;
};

/// \cond HIDE_SPECIALIZATION_DOCUMENTATION

// now create MorphologyHistogram partial specializations using the VectorMorphologyHistogram
// as base class

template <typename TCompare>
class MorphologyHistogram<unsigned char, TCompare> : public VectorMorphologyHistogram<unsigned char, TCompare>
{};

template <typename TCompare>
class MorphologyHistogram<signed char, TCompare> : public VectorMorphologyHistogram<signed char, TCompare>
{};

template <typename TCompare>
class MorphologyHistogram<bool, TCompare> : public VectorMorphologyHistogram<bool, TCompare>
{};

/// \endcond

} // end namespace Function
} // end namespace itk

#endif
