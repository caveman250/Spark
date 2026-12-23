#pragma once

#include "engine/render/render_fwd.h"

#if METAL_RENDERER

#ifdef __OBJC__
// Protocols
@protocol MTLBuffer;
@protocol MTLCommandQueue;
@protocol MTLDepthStencilState;
@protocol MTLDevice;
@protocol MTLDrawable;
@protocol MTLRenderCommandEncoder;
@protocol MTLRenderPipelineState;
@protocol MTLTexture;
@protocol MTLCommandBuffer;

// Classes
@class MTLRenderPassDescriptor;
@class NSWindow;
@class SparkView;
@class MTLRenderPassColorAttachmentDescriptor;

// Protocols
typedef id<MTLBuffer> MTLBufferPtr;
typedef id<MTLCommandQueue> MTLCommandQueuePtr;
typedef id<MTLDepthStencilState> MTLDepthStencilStatePtr;
typedef id<MTLDevice> MTLDevicePtr;
typedef id<MTLDrawable> MTLDrawablePtr;
typedef id<MTLRenderCommandEncoder> MTLRenderCommandEncoderPtr;
typedef id<MTLRenderPipelineState> RenderPipelineStatePtr;
typedef id<MTLTexture> MTLTexturePtr;
typedef id<MTLCommandBuffer> MTLCommandBufferPtr;

// Classes
typedef MTLRenderPassDescriptor* MTLRenderPassDescriptorPtr;
typedef NSWindow* NSWindowPtr;
typedef SparkView* SparkViewPtr;
typedef MTLRenderPassColorAttachmentDescriptor* MTLRenderPassColorAttachmentDescriptorPtr;

#else
// Protocols
typedef void* MTLBufferPtr;
typedef void* MTLCommandQueuePtr;
typedef void* MTLDepthStencilStatePtr;
typedef void* MTLDevicePtr;
typedef void* MTLDrawablePtr;
typedef void* MTLRenderCommandEncoderPtr;
typedef void* RenderPipelineStatePtr;
typedef void* MTLTexturePtr;
typedef void* MTLCommandBufferPtr;
typedef void* MTLRenderPassColorAttachmentDescriptorPtr;

// Classes
typedef void* MTLRenderPassDescriptorPtr;
typedef void* NSWindowPtr;
typedef void* SparkViewPtr;
#endif

#endif