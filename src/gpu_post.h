/* SPDX-License-Identifier: MIT -- Copyright (c) 2026 tojala1998. See LICENSE-MIT. */
/* What the port adds to the finished picture: ambient occlusion, glow, anti-aliasing,
 * sharpening and the scaling to the window. See gpu_post.c. */
#ifndef SPYRO_GPU_POST_H
#define SPYRO_GPU_POST_H

#include <d3d11.h>
#include <stdint.h>

typedef struct {
    ID3D11Texture2D *tex;               /* BGRA8 */
    ID3D11RenderTargetView *rtv;
    ID3D11ShaderResourceView *srv;
    uint32_t w, h;
} PostImage;

/* How the camera sees the world: half the view's height and width at a distance
 * of 1, and the nearest and farthest it draws. */
typedef struct { float tan_x, tan_y, znear, zfar; } PostView;

/* Gets the shaders ready in the background; until they are, the calls below that
 * return a value do nothing and return 0. */
void post_start(ID3D11Device *dev, ID3D11DeviceContext *ctx);

/* These leave the pipeline's state changed: targets, shaders, viewport and all. */

/* Darkens creases and corners of a picture from its depth. quality 1 or 2. */
int post_occlusion(const PostImage *im, ID3D11ShaderResourceView *depth, const PostView *view, int quality);
/* Light spilling from what is bright, by 0 to 1. */
int post_glow(const PostImage *im, float strength);
/* Smooths edges (SMAA), then sharpens by 0 to 1. Alpha stays as it is. */
int post_edges(const PostImage *im, int smaa, float sharpness);
/* Draws a picture into a rectangle of a target, without blur or jagged lines. */
int post_scale(ID3D11ShaderResourceView *from, uint32_t w, uint32_t h, ID3D11RenderTargetView *to,
               float x, float y, float to_w, float to_h);

#endif
