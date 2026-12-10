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
#include <Containers.h>

#include "AppSettings.h"

// Command-line bake benchmark. Example:
//   BakingLab.exe -bench -scene=0 -lightmap=64 -samples=16 -mode=8 -solve=4 -out=out.raw
// The harness applies the requested settings, drives a bake to completion with a fixed random
// seed, reports wall-clock bake time, and optionally compares the light map against a reference.
// @SStudio paultang
struct BenchmarkOptions
{
    bool Enabled = false;

    int32 SceneIdx = int32(Scenes::Box);
    int32 LightMapResolution = 256;
    int32 SqrtNumSamples = 25;
    int32 BakeModeIdx = int32(BakeModes::SG5);
    int32 SolveModeIdx = int32(SolveModes::RunningAverageNN);
    int32 SampleModeIdx = int32(SampleModes::CMJ);

    uint32 Seed = 1u;
    float TimeoutSeconds = 900.0f;

    // BVH build mode: 0 = static, 1 = dynamic (default), 2 = static + high quality
    // Measured on Sponza with incoherent bake rays: dynamic is about 9% faster than the static
    // builder and about 14% faster than the high quality builder, so dynamic stays the default.
    // Kept as a switch so the comparison can be repeated on other scenes.
    int32 BVHMode = 1;

    // 0 keeps the automatic thread count, otherwise the bake runs with exactly this many threads
    int32 NumThreads = 0;

    // -1 leaves the setting untouched, otherwise selects a BlueNoiseModes value
    int32 BlueNoiseMode = -1;

    std::wstring Label;
    std::wstring OutputPath;
    std::wstring ReferencePath;
};

// Non-owning view over the baked light map slices held by MeshBaker
struct LightMapView
{
    const Float4* Slices[AppSettings::MaxBasisCount] = { };
    uint32 Width = 0;
    uint32 Height = 0;
    uint32 NumSlices = 0;
};

namespace Benchmark
{
    extern BenchmarkOptions Options;

    // Parses the raw Win32 command line. Returns true when "-bench" is present
    bool ParseCommandLine(const wchar* commandLine);

    // Raw light map container: magic, version, width, height, slice count, then float4 texels
    bool SaveLightMap(const wchar* path, const LightMapView& view);
    bool LoadLightMap(const wchar* path, std::vector<Float4>& texels, uint32& width, uint32& height,
                      uint32& numSlices);

    // Prints per-slice mean/std and, when a reference is given, the RMSE against it
    void ReportQuality(const LightMapView& view, const wchar* referencePath);
}
