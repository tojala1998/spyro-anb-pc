/* SPDX-License-Identifier: MIT -- Copyright (c) 2026 tojala1998. See LICENSE-MIT. */
/*
 * What the port adds to the finished picture. See gpu_post.h; gpu_backend.c says
 * when: the occlusion before the glows and the glare go on top, the edges after
 * them and before the health and magic, which so stay as sharp as they are.
 *
 * The anti-aliasing is SMAA 1x by Jimenez et al. (src/smaa, MIT). The occlusion
 * follows the horizon search of "Practical Realtime Strategies for Accurate
 * Indirect Occlusion" (Jimenez et al., 2016), written here from the paper's
 * maths: half the picture's size, two directions a pixel turned in a 4x4
 * pattern, and that pattern averaged out again along surfaces.
 */
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3dcompiler.h>
#include <math.h>
#include <process.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gpu_post.h"
#include "smaa/AreaTex.h"
#include "smaa/SearchTex.h"

static ID3D11Device *s_dev;
static ID3D11DeviceContext *s_ctx;
static volatile LONG s_ready;

/* ---- shaders --------------------------------------------------------- */
#define CONSTS "cbuffer P : register(b0) { float4 rt, a, b, c; };\n"     /* rt: 1/w, 1/h, w, h of the target */

static const char VS[] =
    "void main(uint id : SV_VertexID, out float4 p : SV_Position, out float2 t : TEXCOORD0) {\n"
    "  t = float2((id << 1) & 2, id & 2); p = float4(t * float2(2, -2) + float2(-1, 1), 0, 1);\n"
    "}\n";

static const char SMAA_HEAD[] =
    CONSTS
    "#define SMAA_RT_METRICS rt\n"
    "#define SMAA_HLSL_4_1\n"
    "#define SMAA_PRESET_ULTRA\n"
    "#line 1\n";
static const char SMAA_TAIL[] =
    "\nTexture2D t0 : register(t0); Texture2D t1 : register(t1); Texture2D t2 : register(t2);\n"
    "float4 edges(float4 p : SV_Position, float2 t : TEXCOORD0) : SV_Target {\n"
    "  float4 o[3]; SMAAEdgeDetectionVS(t, o); return float4(SMAAColorEdgeDetectionPS(t, o, t0), 0, 0);\n"
    "}\n"
    "float4 weights(float4 p : SV_Position, float2 t : TEXCOORD0) : SV_Target {\n"
    "  float4 o[3]; float2 px; SMAABlendingWeightCalculationVS(t, px, o);\n"
    "  return SMAABlendingWeightCalculationPS(t, px, o, t0, t1, t2, 0);\n"
    "}\n"
    "float4 blend(float4 p : SV_Position, float2 t : TEXCOORD0) : SV_Target {\n"
    "  float4 o; SMAANeighborhoodBlendingVS(t, o); return SMAANeighborhoodBlendingPS(t, o, t0, t1);\n"
    "}\n";

/* a.x: how much. Away from the average of the four neighbours, and hardly past
 * the brightest and darkest of them, which is where halos would come from. */
static const char SHARPEN[] =
    CONSTS
    "Texture2D t0 : register(t0);\n"
    "float3 at(int2 p) { return t0.Load(int3(clamp(p, 0, int2(rt.zw) - 1), 0)).rgb; }\n"
    "float4 main(float4 p : SV_Position) : SV_Target {\n"
    "  int2 q = int2(p.xy);\n"
    "  float3 e = at(q), n = at(q + int2(0, -1)), w = at(q + int2(-1, 0)), o = at(q + int2(1, 0)), s = at(q + int2(0, 1));\n"
    "  float3 lo = min(e, min(min(n, s), min(w, o))), hi = max(e, max(max(n, s), max(w, o)));\n"
    "  float3 room = (hi - lo) * 0.2 * a.x;\n"
    "  return float4(clamp(e + (e - (n + s + w + o) * 0.25) * 2 * a.x, lo - room, hi + room), 1);\n"
    "}\n";

/* a: the rectangle's corner, and picture pixels per window pixel. Each way on its
 * own: shrinking averages all that a pixel covers, growing is Catmull-Rom. */
static const char SCALE[] =
    CONSTS
    "Texture2D t0 : register(t0);\n"
    "void side(float at, float per, out int first, out int n, out float w[8]) {\n"
    "  int i;\n"
    "  if (per > 1) {\n"
    "    float half_ = min(per, 7) * 0.5, lo = at * per - half_, hi = at * per + half_;\n"
    "    first = (int)floor(lo + 0.0001); n = min((int)ceil(hi - 0.0001) - first, 8);\n"
    "    [unroll] for (i = 0; i < 8; i++) w[i] = max(0, min(first + i + 1, hi) - max(first + i, lo));\n"
    "  } else {\n"
    "    float s = at * per - 0.5, f = s - floor(s);\n"
    "    first = (int)floor(s) - 1; n = 4;\n"
    "    [unroll] for (i = 0; i < 8; i++) w[i] = 0;\n"
    "    w[0] = f * (-0.5 + f * (1 - 0.5 * f)); w[1] = 1 + f * f * (1.5 * f - 2.5);\n"
    "    w[2] = f * (0.5 + f * (2 - 1.5 * f)); w[3] = f * f * (0.5 * f - 0.5);\n"
    "  }\n"
    "}\n"
    "float4 main(float4 p : SV_Position) : SV_Target {\n"
    "  float wx[8], wy[8]; int x0, y0, nx, ny; float3 sum = 0; float all = 0;\n"
    "  side(p.x - a.x, a.z, x0, nx, wx); side(p.y - a.y, a.w, y0, ny, wy);\n"
    "  [loop] for (int y = 0; y < ny; y++) [loop] for (int x = 0; x < nx; x++) {\n"
    "    float w = wx[x] * wy[y];\n"
    "    sum += w * t0.Load(int3(clamp(int2(x0 + x, y0 + y), 0, int2(rt.zw) - 1), 0)).rgb; all += w;\n"
    "  }\n"
    "  return float4(saturate(sum / all), 1);\n"
    "}\n";

#define REACH 160.0f       /* in the game's units; Spyro is about that tall */
#define AMOUNT "0.65"      /* of what the maths says: the level's own light has some shade painted in */

/* a: PostView. b: picture pixels per pixel here, reach in the world, strength.
 * c: where the effect starts to fade with distance, and where it is gone. */
#define VIEW \
    "float dist(float d) { return a.z * a.w / max(a.w - d * (a.w - a.z), 1e-6); }\n" \
    "float3 place(float2 uv, float z) { return float3((uv * 2 - 1) * float2(1, -1) * a.xy * z, z); }\n"

static const char DEPTH[] =
    CONSTS
    "Texture2D<float> t0 : register(t0);\n" VIEW
    "float main(float4 p : SV_Position) : SV_Target { return dist(t0.Load(int3(p.xy * b.xy, 0))); }\n";

static const char OCCLUSION[] =
    CONSTS
    "Texture2D<float> t0 : register(t0);\n" VIEW
    "float3 at(int2 q) { q = clamp(q, 0, int2(rt.zw) - 1); return place((q + 0.5) * rt.xy, t0.Load(int3(q, 0))); }\n"
    /* Along the surface from p: on whichever side two pixels in a row foretell p (1/z is straight across a flat
     * surface), so that p's slope is that of the surface it is on, also next to an edge or a seam. */
    "float3 along(int2 q, float3 p, int2 d) {\n"
    "  float3 l = at(q - d), h = at(q + d);\n"
    "  float el = abs(2 / l.z - 1 / at(q - 2 * d).z - 1 / p.z), eh = abs(2 / h.z - 1 / at(q + 2 * d).z - 1 / p.z);\n"
    "  return el < eh ? p - l : h - p;\n"
    "}\n"
    "float main(float4 sp : SV_Position) : SV_Target {\n"
    "  int2 q = int2(sp.xy);\n"
    "  float3 p = at(q);\n"
    "  if (p.z >= c.y) return 1;\n"
    "  float3 n = normalize(cross(along(q, p, int2(1, 0)), along(q, p, int2(0, 1))));\n"
    "  float3 v = normalize(-p);\n"
    "  if (dot(n, v) < 0) n = -n;\n"
    "  float turn = (((q.x + q.y) & 3) * 4 + (q.x & 3)) / 16.0, start = ((q.y - q.x) & 3) * 0.25;\n"
    /* the reach on screen: no wider than a tenth of it, no smaller than two pixels */
    "  float reach = min(b.z, 0.2 * a.y * p.z), pixels = reach / (a.y * p.z) * 0.5 * rt.w;\n"
    "  if (pixels < 2) return 1;\n"
    "  float seen = 0;\n"
    "  for (int s = 0; s < SLICES; s++) {\n"
    "    float2 dir; sincos((s + turn) * 3.14159265 / SLICES, dir.y, dir.x);\n"
    "    float3 d3 = float3(dir, 0), side = normalize(cross(d3, v)), flat_ = n - side * dot(n, side);\n"
    "    float len = max(length(flat_), 1e-4), cn = saturate(dot(flat_, v) / len);\n"
    "    float g = sign(dot(d3 - v * dot(d3, v), flat_)) * acos(cn), sg = sin(g);\n"
    "    for (int k = 0; k < 2; k++) {\n"
    "      float2 go = dir * float2(1, -1) * (k ? pixels : -pixels);\n"
    "      float top = -1;\n"
    "      for (int j = 0; j < STEPS; j++) {\n"
    "        float f = (j + start + 0.25) / STEPS;\n"
    "        float3 o = at(int2(floor(sp.xy + go * f * f + normalize(go)))) - p;\n"
    "        float l = max(length(o), 1e-4);\n"
    "        float high = lerp(-1, dot(o, v) / l, saturate(2 - 2 * l / reach) * smoothstep(0.08, 0.3, dot(o, n) / l) * smoothstep(0.025, 0.1, dot(o, n) / b.z));\n"
    /* (what hardly rises from the surface is left out: where pieces of ground meet would show as lines) */
    /* what is behind the highest so far opens it again a little: blades of grass are thin */
    "        top = high > top ? high : lerp(top, high, 0.15);\n"
    "      }\n"
    "      float h = g + clamp((k ? 1 : -1) * acos(clamp(top, -1, 1)) - g, -1.5707963, 1.5707963);\n"
    "      seen += len * 0.25 * (cn + 2 * h * sg - cos(2 * h - g));\n"
    "    }\n"
    "  }\n"
    "  return lerp(pow(saturate(seen / SLICES), b.w), 1, smoothstep(c.x, c.y, p.z));\n"
    "}\n";

/* The 4x4 pattern averaged out, over what lies at the same distance. */
static const char SOFTEN[] =
    CONSTS
    "Texture2D<float> t0 : register(t0); Texture2D<float> t1 : register(t1);\n"
    "float main(float4 p : SV_Position) : SV_Target {\n"
    "  int2 q = int2(p.xy), last = int2(rt.zw) - 1;\n"
    "  float z = t1.Load(int3(q, 0)), sum = 0, all = 0;\n"
    "  float2 slope = float2(ddx_fine(z), ddy_fine(z));\n"
    "  slope = clamp(slope, -0.02 * z, 0.02 * z);\n"
    "  [unroll] for (int y = -2; y < 2; y++) [unroll] for (int x = -2; x < 2; x++) {\n"
    "    int2 r = clamp(q + int2(x, y), 0, last);\n"
    "    float w = saturate(1.001 - abs(t1.Load(int3(r, 0)) - z - dot(slope, float2(x, y))) / (0.03 * z));\n"
    "    sum += w * t0.Load(int3(r, 0)); all += w;\n"
    "  }\n"
    "  return all > 0 ? sum / all : t0.Load(int3(q, 0));\n"
    "}\n";

/* Onto the picture, from the four pixels around that lie at its distance. */
static const char APPLY[] =
    CONSTS
    "Texture2D<float> t0 : register(t0); Texture2D<float> t1 : register(t1); Texture2D<float> t2 : register(t2);\n" VIEW
    "float4 main(float4 p : SV_Position) : SV_Target {\n"
    "  float z = dist(t2.Load(int3(p.xy, 0))), sum = 0, all = 0;\n"
    "  if (z >= c.y) return 1;\n"
    "  float2 at = p.xy / b.xy - 0.5, f = frac(at); int2 q = int2(floor(at)), last = int2(c.zw) - 1;\n"
    "  [unroll] for (int i = 0; i < 4; i++) {\n"
    "    int2 o = int2(i & 1, i >> 1), r = clamp(q + o, 0, last);\n"
    "    float2 g = o ? f : 1 - f;\n"
    "    float w = (g.x * g.y + 0.01) / (0.001 + abs(t1.Load(int3(r, 0)) - z) / z);\n"
    "    sum += w * t0.Load(int3(r, 0)); all += w;\n"
    "  }\n"
    "  return 1 - " AMOUNT " * (1 - sum / all);\n"
    "}\n";

/* a.x: taps each way. What is close to full brightness, small. */
static const char BRIGHT[] =
    CONSTS
    "Texture2D t : register(t0); SamplerState s : register(s0);\n"
    "float4 main(float4 p : SV_Position, float2 uv : TEXCOORD0) : SV_Target {\n"
    "  float3 sum = 0;\n"
    "  [loop] for (int y = 0; y < (int)a.x; y++)\n"
    "    [loop] for (int x = 0; x < (int)a.x; x++) {\n"
    "      float3 c = t.SampleLevel(s, uv + (float2(x, y) + 0.5 - a.x * 0.5) / a.x * rt.xy, 0).rgb;\n"
    "      float top = max(c.r, max(c.g, c.b)), low = min(c.r, min(c.g, c.b));\n"
    /* fire and magic count sooner than pale walls and skies: they have colour or are white hot */
    "      sum += c * smoothstep(0.6, 1.0, top) * lerp(smoothstep(0.85, 1.0, low), 1, saturate((top - low) * 1.5));\n"
    "    }\n"
    "  return float4(sum / (a.x * a.x), 1);\n"
    "}\n";

/* Half the size: the sixteen pixels around, in four goes. a: 1/w, 1/h of what is read. */
static const char SHRINK[] =
    CONSTS
    "Texture2D t : register(t0); SamplerState s : register(s0);\n"
    "float4 main(float4 p : SV_Position, float2 uv : TEXCOORD0) : SV_Target {\n"
    "  return (t.SampleLevel(s, uv + a.xy * float2(-1, -1), 0) + t.SampleLevel(s, uv + a.xy * float2(1, -1), 0)\n"
    "        + t.SampleLevel(s, uv + a.xy * float2(-1, 1), 0) + t.SampleLevel(s, uv + a.xy * float2(1, 1), 0)) / 4;\n"
    "}\n";

/* Twice the size, soft. a: 1/w, 1/h of what is read, and how much. */
static const char GROW[] =
    CONSTS
    "Texture2D t : register(t0); SamplerState s : register(s0);\n"
    "float4 main(float4 p : SV_Position, float2 uv : TEXCOORD0) : SV_Target {\n"
    "  float4 sum = 0;\n"
    "  for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++)\n"
    "    sum += t.SampleLevel(s, uv + a.xy * float2(x, y), 0) * (2 - abs(x)) * (2 - abs(y));\n"
    "  return sum / 16 * a.z;\n"
    "}\n";

enum { PS_BRIGHT, PS_SHRINK, PS_GROW, PS_EDGES, PS_WEIGHTS, PS_BLEND, PS_SHARPEN, PS_SCALE, PS_DEPTH, PS_OCCLUSION, PS_OCCLUSION_HIGH, PS_SOFTEN, PS_APPLY, PS_COUNT };

typedef struct { float rt[4], a[4], b[4], c[4]; } Consts;

static ID3D11VertexShader *s_vs;
static ID3D11PixelShader *s_ps[PS_COUNT];
static ID3D11Buffer *s_cb;
static ID3D11SamplerState *s_linear;
static ID3D11RasterizerState *s_raster;
static ID3D11BlendState *s_rgb, *s_multiply, *s_add, *s_screen;
static ID3D11ShaderResourceView *s_area, *s_search;

static ID3DBlob *build(const char *src, size_t len, const char *entry, const char *target, const D3D_SHADER_MACRO *defs)
{
    ID3DBlob *b = NULL, *err = NULL;
    if (FAILED(D3DCompile(src, len, NULL, defs, NULL, entry, target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &b, &err)))
        fprintf(stderr, "[post] %s: %s\n", entry, err ? (const char *)ID3D10Blob_GetBufferPointer(err) : "?");
    if (err)
        ID3D10Blob_Release(err);
    return b;
}

static int make_ps(int which, const char *src, size_t len, const char *entry, const D3D_SHADER_MACRO *defs)
{
    ID3DBlob *b = build(src, len, entry, "ps_5_0", defs);
    HRESULT hr = b ? ID3D11Device_CreatePixelShader(s_dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &s_ps[which]) : E_FAIL;
    if (b)
        ID3D10Blob_Release(b);
    return SUCCEEDED(hr);
}

static int make_table(const void *data, uint32_t w, uint32_t h, uint32_t pitch, DXGI_FORMAT f, ID3D11ShaderResourceView **srv)
{
    D3D11_TEXTURE2D_DESC d = { 0 };
    D3D11_SUBRESOURCE_DATA in = { data, pitch, 0 };
    ID3D11Texture2D *t;
    HRESULT hr;

    d.Width = w; d.Height = h; d.MipLevels = d.ArraySize = 1;
    d.Format = f; d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_IMMUTABLE;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(ID3D11Device_CreateTexture2D(s_dev, &d, &in, &t)))
        return 0;
    hr = ID3D11Device_CreateShaderResourceView(s_dev, (ID3D11Resource *)t, NULL, srv);
    ID3D11Texture2D_Release(t);
    return SUCCEEDED(hr);
}

static int make_smaa(void)
{
    HRSRC r = FindResourceA(NULL, "SMAA_HLSL", MAKEINTRESOURCEA(10));   /* RT_RCDATA */
    HGLOBAL g = r ? LoadResource(NULL, r) : NULL;
    const char *file = g ? (const char *)LockResource(g) : NULL;
    const size_t n = file ? SizeofResource(NULL, r) : 0, head = sizeof SMAA_HEAD - 1, tail = sizeof SMAA_TAIL - 1;
    char *src = file ? (char *)malloc(head + n + tail) : NULL;
    int ok;

    if (!src)
        return 0;
    memcpy(src, SMAA_HEAD, head);
    memcpy(src + head, file, n);
    memcpy(src + head + n, SMAA_TAIL, tail);
    ok = make_ps(PS_EDGES, src, head + n + tail, "edges", NULL)
      && make_ps(PS_WEIGHTS, src, head + n + tail, "weights", NULL)
      && make_ps(PS_BLEND, src, head + n + tail, "blend", NULL);
    free(src);
    return ok && make_table(areaTexBytes, AREATEX_WIDTH, AREATEX_HEIGHT, AREATEX_PITCH, DXGI_FORMAT_R8G8_UNORM, &s_area)
              && make_table(searchTexBytes, SEARCHTEX_WIDTH, SEARCHTEX_HEIGHT, SEARCHTEX_PITCH, DXGI_FORMAT_R8_UNORM, &s_search);
}

static int make_states(void)
{
    D3D11_BUFFER_DESC bd = { sizeof(Consts), D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0 };
    D3D11_SAMPLER_DESC sm = { 0 };
    D3D11_RASTERIZER_DESC rd = { 0 };
    D3D11_BLEND_DESC bl = { 0 };
    D3D11_RENDER_TARGET_BLEND_DESC *t = &bl.RenderTarget[0];

    sm.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    sm.AddressU = sm.AddressV = sm.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    t->SrcBlend = t->SrcBlendAlpha = D3D11_BLEND_ONE;
    t->DestBlend = t->DestBlendAlpha = D3D11_BLEND_ZERO;
    t->BlendOp = t->BlendOpAlpha = D3D11_BLEND_OP_ADD;
    t->RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE;
    if (FAILED(ID3D11Device_CreateBuffer(s_dev, &bd, NULL, &s_cb)) || FAILED(ID3D11Device_CreateSamplerState(s_dev, &sm, &s_linear))
        || FAILED(ID3D11Device_CreateRasterizerState(s_dev, &rd, &s_raster)) || FAILED(ID3D11Device_CreateBlendState(s_dev, &bl, &s_rgb)))
        return 0;
    t->BlendEnable = TRUE;
    t->SrcBlend = D3D11_BLEND_ZERO;
    t->DestBlend = D3D11_BLEND_SRC_COLOR;
    if (FAILED(ID3D11Device_CreateBlendState(s_dev, &bl, &s_multiply)))
        return 0;
    t->SrcBlend = D3D11_BLEND_ONE;
    t->DestBlend = D3D11_BLEND_ONE;
    if (FAILED(ID3D11Device_CreateBlendState(s_dev, &bl, &s_add)))
        return 0;
    t->SrcBlend = D3D11_BLEND_INV_DEST_COLOR;       /* added, but never past white */
    return SUCCEEDED(ID3D11Device_CreateBlendState(s_dev, &bl, &s_screen));
}

/* On a thread of its own: the compiler takes a second or so over SMAA. */
static unsigned __stdcall prepare(void *arg)
{
    static const D3D_SHADER_MACRO two[] = { { "SLICES", "2" }, { "STEPS", "4" }, { NULL, NULL } };
    static const D3D_SHADER_MACRO three[] = { { "SLICES", "3" }, { "STEPS", "6" }, { NULL, NULL } };
    const ULONGLONG t0 = GetTickCount64();
    ID3DBlob *b = build(VS, sizeof VS - 1, "main", "vs_5_0", NULL);
    int ok = b && SUCCEEDED(ID3D11Device_CreateVertexShader(s_dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &s_vs));

    (void)arg;
    if (b)
        ID3D10Blob_Release(b);
    ok = ok && make_states()
      && make_ps(PS_SCALE, SCALE, sizeof SCALE - 1, "main", NULL)
      && make_ps(PS_SHARPEN, SHARPEN, sizeof SHARPEN - 1, "main", NULL)
      && make_ps(PS_BRIGHT, BRIGHT, sizeof BRIGHT - 1, "main", NULL)
      && make_ps(PS_SHRINK, SHRINK, sizeof SHRINK - 1, "main", NULL)
      && make_ps(PS_GROW, GROW, sizeof GROW - 1, "main", NULL)
      && make_ps(PS_DEPTH, DEPTH, sizeof DEPTH - 1, "main", NULL)
      && make_ps(PS_OCCLUSION, OCCLUSION, sizeof OCCLUSION - 1, "main", two)
      && make_ps(PS_OCCLUSION_HIGH, OCCLUSION, sizeof OCCLUSION - 1, "main", three)
      && make_ps(PS_SOFTEN, SOFTEN, sizeof SOFTEN - 1, "main", NULL)
      && make_ps(PS_APPLY, APPLY, sizeof APPLY - 1, "main", NULL)
      && make_smaa();
    fprintf(stderr, "[post] shaders %s in %llu ms\n", ok ? "ready" : "FAILED", GetTickCount64() - t0);
    if (ok)
        InterlockedExchange(&s_ready, 1);
    return 0;
}

void post_start(ID3D11Device *dev, ID3D11DeviceContext *ctx)
{
    HANDLE t;
    s_dev = dev;
    s_ctx = ctx;
    t = (HANDLE)_beginthreadex(NULL, 0, prepare, NULL, 0, NULL);
    if (t) {
        SetThreadPriority(t, THREAD_PRIORITY_BELOW_NORMAL);
        CloseHandle(t);
    }
}

/* ---- pictures of our own --------------------------------------------- */
static void drop(PostImage *im)
{
    if (im->srv) ID3D11ShaderResourceView_Release(im->srv);
    if (im->rtv) ID3D11RenderTargetView_Release(im->rtv);
    if (im->tex) ID3D11Texture2D_Release(im->tex);
    memset(im, 0, sizeof *im);
}

static int fit(PostImage *im, uint32_t w, uint32_t h, DXGI_FORMAT f)
{
    D3D11_TEXTURE2D_DESC d = { 0 };

    if (im->tex && im->w == w && im->h == h)
        return 1;
    drop(im);
    d.Width = w; d.Height = h; d.MipLevels = d.ArraySize = 1;
    d.Format = f; d.SampleDesc.Count = 1;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    if (FAILED(ID3D11Device_CreateTexture2D(s_dev, &d, NULL, &im->tex))
        || FAILED(ID3D11Device_CreateRenderTargetView(s_dev, (ID3D11Resource *)im->tex, NULL, &im->rtv))
        || FAILED(ID3D11Device_CreateShaderResourceView(s_dev, (ID3D11Resource *)im->tex, NULL, &im->srv))) {
        drop(im);
        return 0;
    }
    im->w = w;
    im->h = h;
    return 1;
}

/* One pass over a rectangle of a target. */
static void pass(int ps, ID3D11RenderTargetView *to, float x, float y, float w, float h, const Consts *c, ID3D11BlendState *blend,
                 ID3D11ShaderResourceView *t0, ID3D11ShaderResourceView *t1, ID3D11ShaderResourceView *t2)
{
    static ID3D11ShaderResourceView *const none[4];
    ID3D11ShaderResourceView *in[3];
    ID3D11SamplerState *sm[2];
    D3D11_VIEWPORT vp;
    D3D11_MAPPED_SUBRESOURCE m;

    in[0] = t0; in[1] = t1; in[2] = t2;
    sm[0] = sm[1] = s_linear;
    vp.TopLeftX = x; vp.TopLeftY = y; vp.Width = w; vp.Height = h; vp.MinDepth = 0; vp.MaxDepth = 1;
    if (FAILED(ID3D11DeviceContext_Map(s_ctx, (ID3D11Resource *)s_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m)))
        return;
    memcpy(m.pData, c, sizeof *c);
    ID3D11DeviceContext_Unmap(s_ctx, (ID3D11Resource *)s_cb, 0);
    ID3D11DeviceContext_PSSetShaderResources(s_ctx, 0, 4, none);
    ID3D11DeviceContext_OMSetRenderTargets(s_ctx, 1, &to, NULL);
    ID3D11DeviceContext_RSSetViewports(s_ctx, 1, &vp);
    ID3D11DeviceContext_RSSetState(s_ctx, s_raster);
    ID3D11DeviceContext_OMSetBlendState(s_ctx, blend, NULL, 0xFFFFFFFF);
    ID3D11DeviceContext_OMSetDepthStencilState(s_ctx, NULL, 0);
    ID3D11DeviceContext_IASetInputLayout(s_ctx, NULL);
    ID3D11DeviceContext_IASetPrimitiveTopology(s_ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_VSSetShader(s_ctx, s_vs, NULL, 0);
    ID3D11DeviceContext_PSSetShader(s_ctx, s_ps[ps], NULL, 0);
    ID3D11DeviceContext_PSSetConstantBuffers(s_ctx, 0, 1, &s_cb);
    ID3D11DeviceContext_PSSetSamplers(s_ctx, 0, 2, sm);
    ID3D11DeviceContext_PSSetShaderResources(s_ctx, 0, 3, in);
    ID3D11DeviceContext_Draw(s_ctx, 3, 0);
    ID3D11DeviceContext_PSSetShaderResources(s_ctx, 0, 4, none);
}

static void size(Consts *c, uint32_t w, uint32_t h)
{
    c->rt[0] = 1.0f / (float)w; c->rt[1] = 1.0f / (float)h; c->rt[2] = (float)w; c->rt[3] = (float)h;
}

/* ---- the effects ----------------------------------------------------- */
int post_edges(const PostImage *im, int smaa, float sharpness)
{
    static PostImage was, edges, weights, smooth;
    static const FLOAT zero[4];
    const float w = (float)im->w, h = (float)im->h;
    const int sharpen = sharpness > 0;
    Consts c = { 0 };

    if (!s_ready || (!smaa && !sharpen) || !fit(&was, im->w, im->h, DXGI_FORMAT_B8G8R8A8_UNORM))
        return 0;
    if (smaa && (!fit(&edges, im->w, im->h, DXGI_FORMAT_R8G8_UNORM) || !fit(&weights, im->w, im->h, DXGI_FORMAT_R8G8B8A8_UNORM)
                 || (sharpen && !fit(&smooth, im->w, im->h, DXGI_FORMAT_B8G8R8A8_UNORM))))
        return 0;
    size(&c, im->w, im->h);
    c.a[0] = sharpness;
    ID3D11DeviceContext_OMSetRenderTargets(s_ctx, 0, NULL, NULL);
    ID3D11DeviceContext_CopyResource(s_ctx, (ID3D11Resource *)was.tex, (ID3D11Resource *)im->tex);
    if (smaa) {
        ID3D11DeviceContext_ClearRenderTargetView(s_ctx, edges.rtv, zero);      /* the pass leaves out what is no edge */
        pass(PS_EDGES, edges.rtv, 0, 0, w, h, &c, NULL, was.srv, NULL, NULL);
        pass(PS_WEIGHTS, weights.rtv, 0, 0, w, h, &c, NULL, edges.srv, s_area, s_search);
        pass(PS_BLEND, sharpen ? smooth.rtv : im->rtv, 0, 0, w, h, &c, s_rgb, was.srv, weights.srv, NULL);
    }
    if (sharpen)
        pass(PS_SHARPEN, im->rtv, 0, 0, w, h, &c, s_rgb, smaa ? smooth.srv : was.srv, NULL, NULL);
    return 1;
}

#define GLOWS 5                 /* each half the last: the light reaches about a fifth of the picture */

int post_glow(const PostImage *im, float strength)
{
    static PostImage g[GLOWS];
    uint32_t h = im->h / 2 < 360 ? im->h / 2 : 360;
    const float scale = (float)im->h / (float)(h ? h : 1);
    Consts c = { 0 };
    int i;

    if (!s_ready || h < 64)
        return 0;
    for (i = 0; i < GLOWS; i++)
        if (!fit(&g[i], (uint32_t)((uint64_t)im->w * h / im->h) >> i, h >> i, DXGI_FORMAT_R11G11B10_FLOAT))
            return 0;
    size(&c, g[0].w, g[0].h);
    c.a[0] = ceilf(scale / 2);
    pass(PS_BRIGHT, g[0].rtv, 0, 0, (float)g[0].w, (float)g[0].h, &c, NULL, im->srv, NULL, NULL);
    for (i = 1; i < GLOWS; i++) {
        size(&c, g[i].w, g[i].h);
        c.a[0] = 1.0f / (float)g[i - 1].w; c.a[1] = 1.0f / (float)g[i - 1].h;
        pass(PS_SHRINK, g[i].rtv, 0, 0, (float)g[i].w, (float)g[i].h, &c, NULL, g[i - 1].srv, NULL, NULL);
    }
    c.a[2] = 1;
    for (i = GLOWS - 1; i > 0; i--) {
        size(&c, g[i - 1].w, g[i - 1].h);
        c.a[0] = 1.0f / (float)g[i].w; c.a[1] = 1.0f / (float)g[i].h;
        pass(PS_GROW, g[i - 1].rtv, 0, 0, (float)g[i - 1].w, (float)g[i - 1].h, &c, s_add, g[i].srv, NULL, NULL);
    }
    size(&c, im->w, im->h);
    c.a[0] = 1.0f / (float)g[0].w; c.a[1] = 1.0f / (float)g[0].h;
    c.a[2] = strength * 0.3f;
    pass(PS_GROW, im->rtv, 0, 0, (float)im->w, (float)im->h, &c, s_screen, g[0].srv, NULL, NULL);
    return 1;
}

int post_occlusion(const PostImage *im, ID3D11ShaderResourceView *depth, const PostView *view, int quality)
{
    static PostImage z, dark, soft;
    const uint32_t most = quality > 1 ? 1440 : 1080;
    uint32_t h = quality > 1 ? im->h : im->h / 2, w;
    Consts c = { 0 };

    if (h > most)
        h = most;
    w = (uint32_t)((uint64_t)im->w * h / im->h);
    if (!s_ready || w < 16 || h < 16 || view->znear <= 0 || view->zfar <= view->znear || view->tan_y <= 0
        || !fit(&z, w, h, DXGI_FORMAT_R32_FLOAT) || !fit(&dark, w, h, DXGI_FORMAT_R8_UNORM) || !fit(&soft, w, h, DXGI_FORMAT_R8_UNORM))
        return 0;
    size(&c, w, h);
    c.a[0] = view->tan_x; c.a[1] = view->tan_y; c.a[2] = view->znear; c.a[3] = view->zfar;
    c.b[0] = (float)im->w / (float)w; c.b[1] = (float)im->h / (float)h;
    c.b[2] = REACH; c.b[3] = 1.0f;
    c.c[0] = REACH * 30; c.c[1] = REACH * 60; c.c[2] = (float)w; c.c[3] = (float)h;
    pass(PS_DEPTH, z.rtv, 0, 0, (float)w, (float)h, &c, NULL, depth, NULL, NULL);
    pass(quality > 1 ? PS_OCCLUSION_HIGH : PS_OCCLUSION, dark.rtv, 0, 0, (float)w, (float)h, &c, NULL, z.srv, NULL, NULL);
    pass(PS_SOFTEN, soft.rtv, 0, 0, (float)w, (float)h, &c, NULL, dark.srv, z.srv, NULL);
    pass(PS_APPLY, im->rtv, 0, 0, (float)im->w, (float)im->h, &c, s_multiply, soft.srv, z.srv, depth);
    return 1;
}

int post_scale(ID3D11ShaderResourceView *from, uint32_t w, uint32_t h, ID3D11RenderTargetView *to,
               float x, float y, float to_w, float to_h)
{
    Consts c = { 0 };

    if (!s_ready || to_w < 1 || to_h < 1)
        return 0;
    size(&c, w, h);
    c.a[0] = x; c.a[1] = y;
    c.a[2] = (float)w / to_w; c.a[3] = (float)h / to_h;
    pass(PS_SCALE, to, x, y, to_w, to_h, &c, NULL, from, NULL, NULL);
    return 1;
}
