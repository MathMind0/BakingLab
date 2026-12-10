//=================================================================================================
//
//  Baking Lab
//  by MJP and David Neubelt
//  http://mynameismjp.wordpress.com/
//
//  All code licensed under the MIT license
//
//=================================================================================================

#pragma once

#include <PCH.h>
#include <SF11_Math.h>

using namespace SampleFramework11;

// Blue noise masks used to rotate a sample set by a low discrepancy offset.
//
// The offset is applied as a Cranley-Patterson rotation, which translates the whole realization
// inside the unit square. The distribution of the samples is unchanged, only which realization a
// texel or bake group receives, so the estimator stays unbiased while neighbouring results are
// pushed to opposite ends of the domain.
//
// Measurements on this estimator found no reproducible gain, see Tools/bench/README.md. The feature
// is kept because the difference is visible rather than statistical: it changes where the residual
// error sits instead of how large it is, so it is worth judging by eye.
//
// @SStudio paultang
class BlueNoiseMask
{

public:

    // Side length of the rank masks. Light map sizes are multiples of 16 in practice, so the mask
    // tiles without an obvious seam.
    static const uint32 MaskSize = 16;

    // Number of independent rank masks. Two masks form one 2D offset per integration dimension.
    static const uint32 NumMasks = 8;

    // Builds the rank masks with Mitchell's best candidate algorithm. Deterministic for a seed
    void Initialize(uint32 seed);

    // Returns the offset in [0,1)^2 for one position (texel or bake group) and integration dimension
    Float2 Offset(Uint2 pos, uint64 dimIdx) const;

private:

    // Rank in [0,1) of every cell, one mask per index
    float ranks[NumMasks][MaskSize * MaskSize] = { };

    bool initialized = false;
};
