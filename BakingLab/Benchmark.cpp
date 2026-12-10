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

#include "Benchmark.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cfloat>
#include <cmath>
#include <string>
#include <vector>

namespace Benchmark
{

BenchmarkOptions Options;

// ------------------------------------------------------------------------------------------------
// Command line parsing
// ------------------------------------------------------------------------------------------------

// Splits the raw command line into whitespace separated tokens
static void Tokenize(const wchar* commandLine, std::vector<std::wstring>& tokens)
{
    tokens.clear();
    if(commandLine == nullptr)
        return;

    std::wstring current;
    for(const wchar* p = commandLine; *p != 0; ++p)
    {
        const wchar c = *p;
        if(c == L' ' || c == L'\t' || c == L'\r' || c == L'\n')
        {
            if(current.empty() == false)
            {
                tokens.push_back(current);
                current.clear();
            }
        }
        else
        {
            current.push_back(c);
        }
    }

    if(current.empty() == false)
        tokens.push_back(current);
}

// Splits "-key=value" into its two halves. Returns false for anything that is not an option
static bool SplitArg(const std::wstring& token, std::wstring& key, std::wstring& value)
{
    if(token.size() < 2 || token[0] != L'-')
        return false;

    const size_t eq = token.find(L'=');
    if(eq == std::wstring::npos)
    {
        key = token.substr(1);
        value.clear();
    }
    else
    {
        key = token.substr(1, eq - 1);
        value = token.substr(eq + 1);
    }

    return true;
}

// Parses an integer option value defensively rather than trusting the command line
static int32 ToInt(const std::wstring& value, int32 fallback)
{
    if(value.empty())
        return fallback;

    wchar* end = nullptr;
    const long parsed = std::wcstol(value.c_str(), &end, 10);
    if(end == value.c_str())
        return fallback;

    return int32(parsed);
}

bool ParseCommandLine(const wchar* commandLine)
{
    Options = BenchmarkOptions();

    std::vector<std::wstring> tokens;
    Tokenize(commandLine, tokens);

    for(size_t i = 0; i < tokens.size(); ++i)
    {
        std::wstring key;
        std::wstring value;
        if(SplitArg(tokens[i], key, value) == false)
            continue;

        if(key == L"bench")
            Options.Enabled = true;
        else if(key == L"scene")
            Options.SceneIdx = ToInt(value, Options.SceneIdx);
        else if(key == L"lightmap")
            Options.LightMapResolution = ToInt(value, Options.LightMapResolution);
        else if(key == L"samples")
            Options.SqrtNumSamples = ToInt(value, Options.SqrtNumSamples);
        else if(key == L"mode")
            Options.BakeModeIdx = ToInt(value, Options.BakeModeIdx);
        else if(key == L"solve")
            Options.SolveModeIdx = ToInt(value, Options.SolveModeIdx);
        else if(key == L"sampler")
            Options.SampleModeIdx = ToInt(value, Options.SampleModeIdx);
        else if(key == L"seed")
            Options.Seed = uint32(ToInt(value, int32(Options.Seed)));
        else if(key == L"timeout")
            Options.TimeoutSeconds = float(ToInt(value, int32(Options.TimeoutSeconds)));
        else if(key == L"label")
            Options.Label = value;
        else if(key == L"bvh")
        {
            if(value == L"dynamic")
                Options.BVHMode = 1;
            else if(value == L"highq")
                Options.BVHMode = 2;
            else
                Options.BVHMode = 0;
        }
        else if(key == L"out")
            Options.OutputPath = value;
        else if(key == L"ref")
            Options.ReferencePath = value;
        else if(key == L"threads")
            Options.NumThreads = ToInt(value, 0);
        else if(key == L"bluenoise")
            Options.BlueNoiseMode = ToInt(value, -1);
    }

    if(Options.Enabled == false)
        return false;

    Options.SceneIdx = Clamp<int32>(Options.SceneIdx, 0, int32(Scenes::NumValues) - 1);
    Options.LightMapResolution = Clamp<int32>(Options.LightMapResolution, 16, 4096);
    Options.SqrtNumSamples = Clamp<int32>(Options.SqrtNumSamples, 1, 400);
    Options.BakeModeIdx = Clamp<int32>(Options.BakeModeIdx, 0, int32(BakeModes::NumValues) - 1);
    Options.SolveModeIdx = Clamp<int32>(Options.SolveModeIdx, 0, int32(SolveModes::NumValues) - 1);
    Options.SampleModeIdx = Clamp<int32>(Options.SampleModeIdx, 0, int32(SampleModes::NumValues) - 1);
    Options.TimeoutSeconds = Max(Options.TimeoutSeconds, 1.0f);

    return true;
}

// ------------------------------------------------------------------------------------------------
// Raw light map serialization
// ------------------------------------------------------------------------------------------------

struct LightMapHeader
{
    char Magic[4];
    int32 Version;
    int32 Width;
    int32 Height;
    int32 NumSlices;
};

static const char LightMapMagic[4] = { 'B', 'L', 'M', 'F' };
static const int32 LightMapVersion = 1;

bool SaveLightMap(const wchar* path, const LightMapView& view)
{
    if(path == nullptr || view.NumSlices == 0 || view.Width == 0 || view.Height == 0)
        return false;

    FILE* file = nullptr;
    if(_wfopen_s(&file, path, L"wb") != 0 || file == nullptr)
        return false;

    LightMapHeader header;
    memcpy(header.Magic, LightMapMagic, sizeof(header.Magic));
    header.Version = LightMapVersion;
    header.Width = int32(view.Width);
    header.Height = int32(view.Height);
    header.NumSlices = int32(view.NumSlices);

    bool ok = fwrite(&header, sizeof(header), 1, file) == 1;

    const size_t texelsPerSlice = size_t(view.Width) * size_t(view.Height);
    for(uint32 sliceIdx = 0; ok && sliceIdx < view.NumSlices; ++sliceIdx)
    {
        if(view.Slices[sliceIdx] == nullptr)
        {
            ok = false;
            break;
        }
        ok = fwrite(view.Slices[sliceIdx], sizeof(Float4), texelsPerSlice, file) == texelsPerSlice;
    }

    fclose(file);
    return ok;
}

bool LoadLightMap(const wchar* path, std::vector<Float4>& texels, uint32& width, uint32& height,
                  uint32& numSlices)
{
    texels.clear();
    width = height = numSlices = 0;

    if(path == nullptr)
        return false;

    FILE* file = nullptr;
    if(_wfopen_s(&file, path, L"rb") != 0 || file == nullptr)
        return false;

    LightMapHeader header;
    if(fread(&header, sizeof(header), 1, file) != 1)
    {
        fclose(file);
        return false;
    }

    if(memcmp(header.Magic, LightMapMagic, sizeof(header.Magic)) != 0 || header.Version != LightMapVersion ||
       header.Width <= 0 || header.Height <= 0 || header.NumSlices <= 0 ||
       header.NumSlices > int32(AppSettings::MaxBasisCount))
    {
        fclose(file);
        return false;
    }

    width = uint32(header.Width);
    height = uint32(header.Height);
    numSlices = uint32(header.NumSlices);

    const size_t texelCount = size_t(width) * size_t(height) * size_t(numSlices);
    texels.resize(texelCount);

    const bool ok = fread(texels.data(), sizeof(Float4), texelCount, file) == texelCount;
    fclose(file);

    if(ok == false)
    {
        texels.clear();
        width = height = numSlices = 0;
    }

    return ok;
}

// ------------------------------------------------------------------------------------------------
// Quality reporting
// ------------------------------------------------------------------------------------------------

// Luminance of the RGB part, used so the report is comparable across encodings
static float LuminanceOf(const Float4& value)
{
    return 0.2126f * value.x + 0.7152f * value.y + 0.0722f * value.z;
}

void ReportQuality(const LightMapView& view, const wchar* referencePath)
{
    if(view.NumSlices == 0 || view.Width == 0 || view.Height == 0)
    {
        printf("[bench] quality: empty light map, nothing to report\n");
        return;
    }

    const size_t texelsPerSlice = size_t(view.Width) * size_t(view.Height);

    for(uint32 sliceIdx = 0; sliceIdx < view.NumSlices; ++sliceIdx)
    {
        const Float4* slice = view.Slices[sliceIdx];
        if(slice == nullptr)
            continue;

        double sumLum = 0.0;
        double sumLumSq = 0.0;
        double minLum = DBL_MAX;
        double maxLum = -DBL_MAX;

        for(size_t i = 0; i < texelsPerSlice; ++i)
        {
            const double lum = double(LuminanceOf(slice[i]));
            sumLum += lum;
            sumLumSq += lum * lum;
            minLum = Min(minLum, lum);
            maxLum = Max(maxLum, lum);
        }

        const double mean = sumLum / double(texelsPerSlice);
        const double variance = Max(0.0, sumLumSq / double(texelsPerSlice) - mean * mean);

        printf("[bench] slice=%u mean_lum=%.6f std_lum=%.6f min=%.6f max=%.6f\n",
               sliceIdx, float(mean), float(std::sqrt(variance)), float(minLum), float(maxLum));
    }

    if(referencePath == nullptr || referencePath[0] == 0)
        return;

    std::vector<Float4> reference;
    uint32 refWidth = 0;
    uint32 refHeight = 0;
    uint32 refSlices = 0;
    if(LoadLightMap(referencePath, reference, refWidth, refHeight, refSlices) == false)
    {
        printf("[bench] quality: failed to load reference '%ws'\n", referencePath);
        return;
    }

    if(refWidth != view.Width || refHeight != view.Height || refSlices != view.NumSlices)
    {
        printf("[bench] quality: reference dimension mismatch (got %ux%u x%u, expected %ux%u x%u)\n",
               view.Width, view.Height, view.NumSlices, refWidth, refHeight, refSlices);
        return;
    }

    double sumSqErr = 0.0;
    double sumSqRef = 0.0;
    double sumLumErr = 0.0;
    double sumLum = 0.0;
    double maxAbsErr = 0.0;
    size_t sampleCount = 0;

    std::vector<double> perSliceSqErr(view.NumSlices, 0.0);

    for(uint32 sliceIdx = 0; sliceIdx < view.NumSlices; ++sliceIdx)
    {
        const Float4* slice = view.Slices[sliceIdx];
        if(slice == nullptr)
            continue;

        // The reference is stored slice-major, matching SaveLightMap
        const Float4* refSlice = reference.data() + texelsPerSlice * sliceIdx;

        for(size_t i = 0; i < texelsPerSlice; ++i)
        {
            const double dx = double(slice[i].x) - double(refSlice[i].x);
            const double dy = double(slice[i].y) - double(refSlice[i].y);
            const double dz = double(slice[i].z) - double(refSlice[i].z);

            const double sqErr = dx * dx + dy * dy + dz * dz;
            sumSqErr += sqErr;
            perSliceSqErr[sliceIdx] += sqErr;
            sampleCount += 3;
            maxAbsErr = Max(maxAbsErr, Max(std::abs(dx), Max(std::abs(dy), std::abs(dz))));

            sumSqRef += double(refSlice[i].x) * double(refSlice[i].x) +
                        double(refSlice[i].y) * double(refSlice[i].y) +
                        double(refSlice[i].z) * double(refSlice[i].z);

            const double lumErr = double(LuminanceOf(slice[i])) - double(LuminanceOf(refSlice[i]));
            sumLumErr += lumErr * lumErr;
            sumLum += double(LuminanceOf(refSlice[i]));
        }
    }

    if(sampleCount == 0)
        return;

    const double rmse = std::sqrt(sumSqErr / double(sampleCount));
    const double refRms = std::sqrt(sumSqRef / double(sampleCount));
    const double relRmse = refRms > 1e-9 ? rmse / refRms : 0.0;
    const double lumRmse = std::sqrt(sumLumErr / double(texelsPerSlice * view.NumSlices));
    const double meanLum = sumLum / double(texelsPerSlice * view.NumSlices);

    printf("[bench] quality: rmse=%.6f rel_rmse=%.6f lum_rmse=%.6f ref_mean_lum=%.6f max_abs_err=%.6f\n",
           float(rmse), float(relRmse), float(lumRmse), float(meanLum), float(maxAbsErr));

    // Low frequency error.
    //
    // Per texel RMSE is dominated by error the bilinear filter averages away. What actually shows up
    // as blotches on a flat wall is the part that survives filtering, so the luminance error field is
    // blurred with a 3x3 box and the RMS of the result is reported as low_freq_rmse.
    // @SStudio paultang
    {
        const int32 width = int32(view.Width);
        const int32 height = int32(view.Height);
        std::vector<double> errorField(texelsPerSlice, 0.0);
        std::vector<double> blurred(texelsPerSlice, 0.0);
        double sumLowFreqSq = 0.0;

        for(uint32 sliceIdx = 0; sliceIdx < view.NumSlices; ++sliceIdx)
        {
            const Float4* slice = view.Slices[sliceIdx];
            if(slice == nullptr)
                continue;

            const Float4* refSlice = reference.data() + texelsPerSlice * sliceIdx;

            for(size_t i = 0; i < texelsPerSlice; ++i)
                errorField[i] = double(LuminanceOf(slice[i])) - double(LuminanceOf(refSlice[i]));

            for(int32 y = 0; y < height; ++y)
            {
                for(int32 x = 0; x < width; ++x)
                {
                    double accum = 0.0;
                    for(int32 dy = -1; dy <= 1; ++dy)
                    {
                        const int32 sy = Clamp<int32>(y + dy, 0, height - 1);
                        for(int32 dx = -1; dx <= 1; ++dx)
                        {
                            const int32 sx = Clamp<int32>(x + dx, 0, width - 1);
                            accum += errorField[size_t(sy) * size_t(width) + size_t(sx)];
                        }
                    }
                    blurred[size_t(y) * size_t(width) + size_t(x)] = accum / 9.0;
                }
            }

            for(size_t i = 0; i < texelsPerSlice; ++i)
                sumLowFreqSq += blurred[i] * blurred[i];
        }

        const double lowFreqRmse = std::sqrt(sumLowFreqSq / double(texelsPerSlice * view.NumSlices));
        printf("[bench] quality: low_freq_rmse=%.6f\n", float(lowFreqRmse));
    }

    for(uint32 sliceIdx = 0; sliceIdx < view.NumSlices; ++sliceIdx)
    {
        const double sliceRmse = std::sqrt(perSliceSqErr[sliceIdx] / double(texelsPerSlice * 3));
        printf("[bench] quality: slice=%u rmse=%.6f\n", sliceIdx, float(sliceRmse));
    }
}

} // namespace Benchmark
