/* SPDX-License-Identifier: MIT -- Copyright (c) 2026 tojala1998. See LICENSE-MIT. */
/* See shot.h. The .png is written by Windows (WIC). */
#define COBJMACROS
#include <windows.h>
#include <initguid.h>
#include <wincodec.h>
#include <stdlib.h>
#include <wchar.h>

#include "extras.h"
#include "setup.h"
#include "shot.h"

typedef struct { uint32_t *pixels; uint32_t w, h; } Shot;

static HRESULT write_png(const wchar_t *path, const Shot *s)
{
    IWICImagingFactory *factory = NULL;
    IWICStream *stream = NULL;
    IWICBitmapEncoder *encoder = NULL;
    IWICBitmapFrameEncode *frame = NULL;
    IWICBitmap *bitmap = NULL;
    WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    HRESULT hr;

    hr = CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory, (void **)&factory);
    if (SUCCEEDED(hr)) hr = IWICImagingFactory_CreateBitmapFromMemory(factory, s->w, s->h, &GUID_WICPixelFormat32bppBGR,
                                                                      s->w * 4, s->w * s->h * 4, (BYTE *)s->pixels, &bitmap);
    if (SUCCEEDED(hr)) hr = IWICImagingFactory_CreateStream(factory, &stream);
    if (SUCCEEDED(hr)) hr = IWICStream_InitializeFromFilename(stream, path, GENERIC_WRITE);
    if (SUCCEEDED(hr)) hr = IWICImagingFactory_CreateEncoder(factory, &GUID_ContainerFormatPng, NULL, &encoder);
    if (SUCCEEDED(hr)) hr = IWICBitmapEncoder_Initialize(encoder, (IStream *)stream, WICBitmapEncoderNoCache);
    if (SUCCEEDED(hr)) hr = IWICBitmapEncoder_CreateNewFrame(encoder, &frame, NULL);
    if (SUCCEEDED(hr)) hr = IWICBitmapFrameEncode_Initialize(frame, NULL);
    if (SUCCEEDED(hr)) hr = IWICBitmapFrameEncode_SetSize(frame, s->w, s->h);
    if (SUCCEEDED(hr)) hr = IWICBitmapFrameEncode_SetPixelFormat(frame, &format);
    if (SUCCEEDED(hr)) hr = IWICBitmapFrameEncode_WriteSource(frame, (IWICBitmapSource *)bitmap, NULL);
    if (SUCCEEDED(hr)) hr = IWICBitmapFrameEncode_Commit(frame);
    if (SUCCEEDED(hr)) hr = IWICBitmapEncoder_Commit(encoder);
    if (frame) IWICBitmapFrameEncode_Release(frame);
    if (encoder) IWICBitmapEncoder_Release(encoder);
    if (stream) IWICStream_Release(stream);
    if (bitmap) IWICBitmap_Release(bitmap);
    if (factory) IWICImagingFactory_Release(factory);
    return hr;
}

static DWORD WINAPI save(LPVOID arg)
{
    Shot *s = (Shot *)arg;
    wchar_t dir[MAX_PATH], path[MAX_PATH + 64];
    SYSTEMTIME t;
    int ok;

    GetLocalTime(&t);
    setup_shots_dir(dir);
    CreateDirectoryW(dir, NULL);
    swprintf(path, MAX_PATH + 64, L"%ls\\Spyro %04d-%02d-%02d %02d.%02d.%02d.%03d.png", dir, t.wYear, t.wMonth, t.wDay,
             t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    ok = SUCCEEDED(write_png(path, s));
    CoUninitialize();
    menu_note(ok ? "Screenshot saved" : "The screenshot could not be saved");
    free(s->pixels);
    free(s);
    return 0;
}

void shot_save(uint32_t *pixels, uint32_t width, uint32_t height)
{
    Shot *s = (Shot *)malloc(sizeof *s);
    HANDLE thread;

    if (s) {
        s->pixels = pixels;
        s->w = width;
        s->h = height;
        thread = CreateThread(NULL, 0, save, s, 0, NULL);
        if (thread) {
            CloseHandle(thread);
            return;
        }
    }
    free(s);
    free(pixels);
}
