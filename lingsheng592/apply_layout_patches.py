#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Copy measured layout patches onto the Lingsheng ITK install (and source, if present).

These headers keep the same comparison and voting rules. They change where pixel
data sits and how many threads a 1024^2 image actually uses. 592-core checks
(5 runs, pinpreload) are in results_layout_592.md. Do not treat that file as a
replacement for the historical 426 measurement CSV.
"""
import os
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
PATCHES = HERE / "patches"
INC = Path(os.environ.get("ITK_INC", "/home/share/nsls_yyq/yyq/ITK-5.4.0-static/install/include/ITK-5.4"))
SRC = Path(os.environ["ITK_SRC"]) if os.environ.get("ITK_SRC") else None

# Install include dir is flat. Source tree keeps the module path.
REL = {
    "itkHoughTransform2DCirclesImageFilter.hxx":
        "Modules/Filtering/ImageFeature/include/itkHoughTransform2DCirclesImageFilter.hxx",
    "itkAnchorErodeDilateImageFilter.h":
        "Modules/Filtering/MathematicalMorphology/include/itkAnchorErodeDilateImageFilter.h",
    "itkAnchorErodeDilateImageFilter.hxx":
        "Modules/Filtering/MathematicalMorphology/include/itkAnchorErodeDilateImageFilter.hxx",
    "itkAnchorOpenCloseImageFilter.h":
        "Modules/Filtering/MathematicalMorphology/include/itkAnchorOpenCloseImageFilter.h",
    "itkAnchorOpenCloseImageFilter.hxx":
        "Modules/Filtering/MathematicalMorphology/include/itkAnchorOpenCloseImageFilter.hxx",
    "itkGrayscaleGeodesicDilateImageFilter.hxx":
        "Modules/Filtering/MathematicalMorphology/include/itkGrayscaleGeodesicDilateImageFilter.hxx",
    "itkGrayscaleGeodesicErodeImageFilter.hxx":
        "Modules/Filtering/MathematicalMorphology/include/itkGrayscaleGeodesicErodeImageFilter.hxx",
    "itkMorphologyHistogram.h":
        "Modules/Filtering/MathematicalMorphology/include/itkMorphologyHistogram.h",
    "itkReconstructionImageFilter.hxx":
        "Modules/Filtering/MathematicalMorphology/include/itkReconstructionImageFilter.hxx",
    "itkMorphologicalWatershedFromMarkersImageFilter.hxx":
        "Modules/Segmentation/Watersheds/include/itkMorphologicalWatershedFromMarkersImageFilter.hxx",
    "itkMorphologicalWatershedImageFilter.hxx":
        "Modules/Segmentation/Watersheds/include/itkMorphologicalWatershedImageFilter.hxx",
    "itkObjectMorphologyImageFilter.hxx":
        "Modules/Filtering/BinaryMathematicalMorphology/include/itkObjectMorphologyImageFilter.hxx",
    "itkDirectedHausdorffDistanceImageFilter.hxx":
        "Modules/Filtering/DistanceMap/include/itkDirectedHausdorffDistanceImageFilter.hxx",
    "itkContourDirectedMeanDistanceImageFilter.hxx":
        "Modules/Filtering/DistanceMap/include/itkContourDirectedMeanDistanceImageFilter.hxx",
    "itkWienerDeconvolutionImageFilter.h":
        "Modules/Filtering/Deconvolution/include/itkWienerDeconvolutionImageFilter.h",
    "itkRichardsonLucyDeconvolutionImageFilter.h":
        "Modules/Filtering/Deconvolution/include/itkRichardsonLucyDeconvolutionImageFilter.h",
}


def main():
    n = 0
    wrote = 0
    for name, rel in REL.items():
        src = PATCHES / name
        if not src.is_file():
            print("patch missing: %s" % src, file=sys.stderr)
            return 1
        text = src.read_text(encoding="utf-8")
        n += 1
        if INC.is_dir():
            dest = INC / name
            dest.write_text(text, encoding="utf-8")
            print("install", dest)
            wrote += 1
        if SRC is not None:
            tree = SRC / rel
            if tree.parent.is_dir():
                tree.write_text(text, encoding="utf-8")
                print("source", tree)
                wrote += 1
    if wrote == 0:
        print("nowhere to write patches (ITK_INC=%s ITK_SRC=%s)" % (INC, SRC), file=sys.stderr)
        return 1
    print("LAYOUT_PATCHES %d" % n)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
