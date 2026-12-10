//=================================================================================================
//
//  Baking Lab
//  by MJP and David Neubelt
//  http://mynameismjp.wordpress.com/
//
//  All code licensed under the MIT license
//
//=================================================================================================

#include "PCH.h"

#include "BlueNoise.h"

#include <cfloat>
#include <vector>

// Squared distance on a torus, so the rank mask tiles without seams @SStudio paultang
static float ToroidalDistSq(const Float2& a, const Float2& b, float size)
{
    float dx = std::abs(a.x - b.x);
    float dy = std::abs(a.y - b.y);
    dx = Min(dx, size - dx);
    dy = Min(dy, size - dy);
    return dx * dx + dy * dy;
}

// Fills one rank mask in [0,1) with Mitchell's best candidate algorithm.
//
// Each cell is visited in turn and the candidate that maximizes the distance to the cells already
// placed wins. Ranking the placement order instead of producing a binary pattern yields a
// progressive mask, so any prefix of the ranks is itself blue noise.
// @SStudio paultang
static void GenerateRankMask(float* ranks, uint32 size, uint32 numCandidates, Random& rng)
{
    const uint32 numCells = size * size;
    const float floatSize = float(size);

    std::vector<Float2> placed;
    placed.reserve(numCells);
    std::vector<uint8> occupied(numCells, 0);

    for(uint32 i = 0; i < numCells; ++i)
    {
        float bestDist = -1.0f;
        uint32 bestCell = 0;

        // The first cell has nothing to avoid, so a single draw is enough
        const uint32 numTries = (i == 0) ? 1 : numCandidates;
        for(uint32 tryIdx = 0; tryIdx < numTries; ++tryIdx)
        {
            const uint32 candidate = rng.RandomUint() % numCells;
            if(occupied[candidate])
                continue;

            const Float2 candidatePos(float(candidate % size), float(candidate / size));

            float minDist = FLT_MAX;
            for(size_t j = 0; j < placed.size(); ++j)
                minDist = Min(minDist, ToroidalDistSq(candidatePos, placed[j], floatSize));

            if(minDist > bestDist)
            {
                bestDist = minDist;
                bestCell = candidate;
            }
        }

        // Every candidate was already taken: fall back to the first free cell so the mask stays a
        // valid permutation even for pathological candidate counts
        if(bestDist < 0.0f)
        {
            for(uint32 cell = 0; cell < numCells; ++cell)
            {
                if(occupied[cell] == 0)
                {
                    bestCell = cell;
                    break;
                }
            }
        }

        occupied[bestCell] = 1;
        placed.push_back(Float2(float(bestCell % size), float(bestCell / size)));
        ranks[bestCell] = float(i) / float(numCells);
    }
}

void BlueNoiseMask::Initialize(uint32 seed)
{
    // Ten candidates is the usual sweet spot between mask quality and build time for masks this
    // small; the whole set builds in a few milliseconds.
    const uint32 numCandidates = 10;

    Random rng;
    rng.SetSeed(seed);

    for(uint32 maskIdx = 0; maskIdx < NumMasks; ++maskIdx)
        GenerateRankMask(ranks[maskIdx], MaskSize, numCandidates, rng);

    initialized = true;
}

Float2 BlueNoiseMask::Offset(Uint2 pos, uint64 dimIdx) const
{
    Assert_(initialized);

    const uint32 x = pos.x & (MaskSize - 1);
    const uint32 y = pos.y & (MaskSize - 1);

    // Each dimension picks a mask pair and a distinct toroidal shift, so the integration dimensions
    // do not end up consuming the same offsets
    const uint32 maskIdxX = uint32(dimIdx * 13 + 0) % NumMasks;
    const uint32 maskIdxY = uint32(dimIdx * 29 + 5) % NumMasks;
    const uint32 shiftX = uint32(dimIdx * 7 + 3);
    const uint32 shiftY = uint32(dimIdx * 11 + 9);

    const uint32 cellX = ((x + shiftX) & (MaskSize - 1)) + ((y + shiftY) & (MaskSize - 1)) * MaskSize;
    const uint32 cellY = ((x + shiftY) & (MaskSize - 1)) + ((y + shiftX) & (MaskSize - 1)) * MaskSize;

    return Float2(ranks[maskIdxX][cellX], ranks[maskIdxY][cellY]);
}
