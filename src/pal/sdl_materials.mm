#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#include <simd/simd.h>
#include <cstddef>
#include <math.h>
#include "material_source.h"
extern "C" {
#include "sdl_scene.h"
#include "rg_globals.h"
#include "rg_pal.h"
}

struct MaterialVertex {
    simd_float2 position, uv;
    simd_float4 color;
};

/* Match InputVertex in materials.metal, including the array stride. */
static_assert(offsetof(MaterialVertex, position) == 0, "Metal input position offset");
static_assert(offsetof(MaterialVertex, uv) == 8, "Metal input UV offset");
static_assert(offsetof(MaterialVertex, color) == 16, "Metal input color offset");
static_assert(sizeof(MaterialVertex) == 32 && alignof(MaterialVertex) == 16, "Metal input vertex stride and alignment");

@interface RGMaterials : NSObject {
@public
    id<MTLDevice> device;
    id<MTLLibrary> library;
    NSMutableDictionary<NSNumber *, id<MTLTexture>> *pages;
    NSMutableDictionary<NSNumber *, id<MTLRenderPipelineState>> *pipelines;
    id<MTLTexture> lastPage;
    /* Glide keeps the bound texture address between frames; mode 7 at a list start reuses it. */
    uint32_t lastAddr;
    bool hasLastAddr;
    id<MTLCommandQueue> sampleQueue;
    id<MTLCommandBuffer> sampleBuffer;
    id<MTLRenderCommandEncoder> sampleEncoder;
    id<MTLTexture> sampleResolved;
    id<MTLTexture> sampleColor;
    NSMutableDictionary<NSNumber *, id<MTLRenderPipelineState>> *composites;
    simd_float2 lastUV[3];
    uint8_t curves[60][128];
}
@end
@implementation RGMaterials
@end

static bool material_curves(RGMaterials *m)
{
    size_t size = 0;
    uint8_t *data = pal_fs_read_all("persos/classiqu.lib", &size);
    if (data && size != 60 * 30) {
        free(data);
        return SDL_SetError("Invalid material library size");
    }
    for (unsigned row = 0; row < 60; ++row) {
        int32_t amplitude = 1000, power = 4, type = 1;
        if (data) {
            const uint8_t *record = data + row * 30;
            memcpy(&amplitude, record + 10, 4);
            memcpy(&power, record + 14, 4);
            memcpy(&type, record + 26, 4);
        }
        for (unsigned i = 0; i < 128; ++i) {
            double angle = -1.5707963267948966 + i * 0.012176715711588347;
            double v = round(amplitude * 0.125 * pow(cos(angle), SDL_max(1, power)));
            if (type == 2) v = 2 * (64 - fabs(v - 64));
            m->curves[row][i] = (uint8_t)SDL_clamp(v, 0., 127.);
        }
    }
    free(data);
    return true;
}

bool sdl_materials_init(SDLScene *scene)
{
    if (scene->materials) return true;
    CAMetalLayer *layer = (__bridge CAMetalLayer *)SDL_GetRenderMetalLayer(scene->renderer);
    RGMaterials *m = [RGMaterials new];
    m->device = layer.device;
    if (!m->device) return SDL_SetError("SDL renderer has no Metal device");
    NSError *error = nil;
    m->library = [m->device newLibraryWithSource:@(material_source) options:nil error:&error];
    if (!m->library) return SDL_SetError("Metal material shaders: %s", error.localizedDescription.UTF8String);
    m->pages = [NSMutableDictionary new];
    m->pipelines = [NSMutableDictionary new];
    m->composites = [NSMutableDictionary new];
    if (!material_curves(m)) return false;
    scene->materials = (__bridge_retained void *)m;
    return true;
}

void sdl_materials_destroy(SDLScene *scene)
{
    RGMaterials *m = (__bridge RGMaterials *)scene->materials;
    if (m && m->sampleEncoder) [m->sampleEncoder endEncoding];
    (void)CFBridgingRelease(scene->materials);
    scene->materials = NULL;
}

void sdl_material_begin_list(SDLScene *scene)
{
    RGMaterials *m = (__bridge RGMaterials *)scene->materials;
    if (m) {
        static const uint16_t phases[] = {102, 256, 358, 256};
        scene->crowd_phase = scene->crowd_enabled
            ? phases[((unsigned)g_match_frames_rendered / 3) % 4] : 0;
        memset(m->lastUV, 0, sizeof(m->lastUV));
        m->lastPage = nil;
    }
}

bool sdl_material_upload(SDLScene *scene, uint32_t address, const uint16_t *pixels)
{
    RGMaterials *m = (__bridge RGMaterials *)scene->materials;
    if (!m || !pixels) return SDL_SetError("Missing material context or texture data");
    MTLTextureDescriptor *desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                                                                   width:256 height:256 mipmapped:NO];
    id<MTLTexture> texture = [m->device newTextureWithDescriptor:desc];
    if (!texture) return SDL_SetError("Unable to allocate a Metal atlas page");
    NSMutableData *storage = [NSMutableData dataWithLength:256 * 256 * 4];
    uint8_t *dst = (uint8_t *)storage.mutableBytes;
    for (unsigned i = 0; i < 256 * 256; ++i) {
        uint16_t p = pixels[i];
        for (int c = 0; c < 3; ++c) {
            unsigned v = (p >> (10 - c * 5)) & 31;
            *dst++ = (uint8_t)((v << 3) | (v >> 2));
        }
        *dst++ = (p & 0x8000) ? 255 : 0;
    }
    [texture replaceRegion:MTLRegionMake2D(0,0,256,256) mipmapLevel:0 withBytes:storage.bytes bytesPerRow:1024];
    m->pages[@(address)] = texture;
    return true;
}

static bool upload_atlas_image(SDLScene *scene, uint32_t address, const char *dir, const char *name)
{
    char path[96];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    PcxImage image;
    if (asset_load_pcx(path, &image) != 0) return SDL_SetError("Cannot load atlas %s", path);
    bool valid = image.width == 256 && image.height == 256 && image.bytes_per_line >= 256 &&
                 !image.is_header_only && (image.num_planes == 3 || image.has_palette);
    if (!valid) {
        asset_free_pcx(&image);
        return SDL_SetError("Invalid 256x256 atlas %s", path);
    }
    NSMutableData *storage = [NSMutableData dataWithLength:256 * 256 * sizeof(uint16_t)];
    uint16_t *pixels = (uint16_t *)storage.mutableBytes;
    for (int y = 0; y < 256; ++y) {
        const uint8_t *row = image.pixels + y * image.num_planes * image.bytes_per_line;
        for (int x = 0; x < 256; ++x) {
            const uint8_t *rgb = image.num_planes == 3 ? row + x : image.palette_rgb + 3 * row[x];
            int step = image.num_planes == 3 ? image.bytes_per_line : 1;
            uint16_t color = ((rgb[0] >> 3) << 10) | ((rgb[step] >> 3) << 5) | (rgb[2*step] >> 3);
            pixels[y * 256 + x] = color == 31 ? 0x801f : color;
        }
    }
    asset_free_pcx(&image);
    return sdl_material_upload(scene, address, pixels);
}

static bool upload_preview_net(SDLScene *scene)
{
    NSMutableData *storage = [NSMutableData dataWithLength:256 * 256 * sizeof(uint16_t)];
    uint16_t *pixels = (uint16_t *)storage.mutableBytes;
    for (int y = 0; y < 256; ++y) {
        for (int x = 0; x < 256; ++x) {
            const bool post = (x >= 8 && x <= 13) || (x >= 242 && x <= 248);
            const bool tape = y <= 23;
            const bool cord = x % 14 < 4 || y % 19 < 4;
            pixels[y * 256 + x] = post ? 0x1a51 : tape ? 0x73bc : cord ? 0x252a : 0x801f;
        }
    }
    return sdl_material_upload(scene, RG_PREVIEW_NET_TEXTURE, pixels);
}

int sdl_material_load_court(void *context, const BodAsset *body, int crowd_enabled)
{
    @autoreleasepool {
        SDLScene *scene = (SDLScene *)context;
        RGMaterials *m = (__bridge RGMaterials *)scene->materials;
        NSMutableDictionary *previous = m->pages;
        m->pages = [NSMutableDictionary new];
        bool ok = true;
        for (unsigned i = 0; i < body->num_textures && ok; ++i)
            ok = upload_atlas_image(scene, i * 0x20000u, "terrains", body->texture_names[i]);
        if (ok) ok = upload_preview_net(scene);
        if (ok) {
            m->lastPage = nil;
            scene->crowd_enabled = crowd_enabled != 0;
        } else {
            m->pages = previous;
        }
        if (!ok) SDL_Log("Court materials: %s", SDL_GetError());
        return ok ? 0 : -1;
    }
}

/* Player skins and the net share the court's page layout at their own base address. */
int sdl_material_load_atlas(void *context, uint32_t texture_base, const char *dir, const BodAsset *body)
{
    @autoreleasepool {
        SDLScene *scene = (SDLScene *)context;
        RGMaterials *m = (__bridge RGMaterials *)scene->materials;
        if (!m || !m->pages) return -1;
        for (unsigned i = 0; i < body->num_textures; ++i) {
            if (!upload_atlas_image(scene, texture_base + i * 0x20000u, dir, body->texture_names[i])) {
                SDL_Log("Mesh materials: %s", SDL_GetError());
                return -1;
            }
        }
        m->lastPage = nil;
        return 0;
    }
}

static void enable_premultiplied_blend(MTLRenderPipelineColorAttachmentDescriptor *color)
{
    color.blendingEnabled = YES;
    color.sourceRGBBlendFactor = MTLBlendFactorOne;
    color.destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
    color.sourceAlphaBlendFactor = MTLBlendFactorOne;
    color.destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
}

static id<MTLRenderPipelineState> pipeline(RGMaterials *m, MTLPixelFormat fmt, bool msaa, bool flat)
{
    NSNumber *key = @(fmt * 4 + 2 * msaa + flat);
    id<MTLRenderPipelineState> state = m->pipelines[key];
    if (state) return state;
    MTLRenderPipelineDescriptor *desc = [MTLRenderPipelineDescriptor new];
    desc.vertexFunction = [m->library newFunctionWithName:@"material_vertex"];
    desc.fragmentFunction = [m->library newFunctionWithName:flat ? @"material_flat_fragment"
                                                                   : @"material_fragment"];
    desc.colorAttachments[0].pixelFormat = fmt;
    if (msaa) desc.rasterSampleCount = 4;
    if (flat) enable_premultiplied_blend(desc.colorAttachments[0]);
    NSError *error = nil;
    state = [m->device newRenderPipelineStateWithDescriptor:desc error:&error];
    if (state) m->pipelines[key] = state;
    else SDL_SetError("Metal material pipeline: %s", error.localizedDescription.UTF8String);
    return state;
}

static MTLPixelFormat target_format(SDL_Renderer *renderer)
{
    SDL_Texture *target = SDL_GetRenderTarget(renderer);
    if (target) {
        if (target->format == SDL_PIXELFORMAT_RGBA32) return MTLPixelFormatRGBA8Unorm;
        if (target->format == SDL_PIXELFORMAT_BGRA32) return MTLPixelFormatBGRA8Unorm;
        SDL_SetError("Material target requires RGBA32 or BGRA32");
        return MTLPixelFormatInvalid;
    }
    CAMetalLayer *layer = (__bridge CAMetalLayer *)SDL_GetRenderMetalLayer(renderer);
    return layer.pixelFormat;
}

bool sdl_material_msaa_supported(const SDLScene *scene)
{
    RGMaterials *m = (__bridge RGMaterials *)scene->materials;
    return m && [m->device supportsTextureSampleCount:4];
}

/* Full pixel size of the attachment SDL draws into. With logical presentation,
 * SDL_GetCurrentRenderOutputSize reports the letterboxed view instead (1280x720
 * inside a 1280x960 drawable), which truncated the offset 16:9 scene. */
static bool target_pixel_size(SDL_Renderer *renderer, int *width, int *height)
{
    SDL_Texture *target = SDL_GetRenderTarget(renderer);
    if (!target) return SDL_GetRenderOutputSize(renderer, width, height);
    float w, h;
    if (!SDL_GetTextureSize(target, &w, &h)) return false;
    *width = (int)w;
    *height = (int)h;
    return true;
}

static bool begin_sample_batch(RGMaterials *m, SDL_Renderer *renderer)
{
    if (m->sampleEncoder) return true;
    int width, height;
    if (!target_pixel_size(renderer, &width, &height)) return false;
    if (!m->sampleQueue) m->sampleQueue = [m->device newCommandQueue];

    MTLTextureDescriptor *desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
        width:(NSUInteger)width height:(NSUInteger)height mipmapped:NO];
    desc.storageMode = MTLStorageModePrivate;
    desc.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    id<MTLTexture> resolved = [m->device newTextureWithDescriptor:desc];
    if (m->sampleColor.width != desc.width || m->sampleColor.height != desc.height) {
        desc.textureType = MTLTextureType2DMultisample;
        desc.sampleCount = 4;
        desc.usage = MTLTextureUsageRenderTarget;
        m->sampleColor = [m->device newTextureWithDescriptor:desc];
    }
    if (!resolved || !m->sampleColor) return SDL_SetError("Unable to allocate Metal 4x MSAA targets");

    MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
    MTLRenderPassColorAttachmentDescriptor *color = pass.colorAttachments[0];
    color.texture = m->sampleColor;
    color.resolveTexture = resolved;
    color.clearColor = MTLClearColorMake(0, 0, 0, 0);
    color.loadAction = MTLLoadActionClear;
    color.storeAction = MTLStoreActionMultisampleResolve;
    id<MTLCommandBuffer> command = [m->sampleQueue commandBuffer];
    id<MTLRenderCommandEncoder> encoder = [command renderCommandEncoderWithDescriptor:pass];
    if (!encoder) return SDL_SetError("Unable to start Metal 4x MSAA pass");

    m->sampleBuffer = command;
    m->sampleEncoder = encoder;
    m->sampleResolved = resolved;
    return true;
}

static id<MTLRenderPipelineState> composite_pipeline(RGMaterials *m, MTLPixelFormat fmt)
{
    id<MTLRenderPipelineState> state = m->composites[@(fmt)];
    if (state) return state;
    MTLRenderPipelineDescriptor *desc = [MTLRenderPipelineDescriptor new];
    desc.vertexFunction = [m->library newFunctionWithName:@"composite_vertex"];
    desc.fragmentFunction = [m->library newFunctionWithName:@"composite_fragment"];
    desc.colorAttachments[0].pixelFormat = fmt;
    enable_premultiplied_blend(desc.colorAttachments[0]);
    NSError *error = nil;
    state = [m->device newRenderPipelineStateWithDescriptor:desc error:&error];
    if (state) m->composites[@(fmt)] = state;
    else SDL_SetError("Metal MSAA composite pipeline: %s", error.localizedDescription.UTF8String);
    return state;
}

bool sdl_material_end_list(SDLScene *scene)
{
    @autoreleasepool {
        RGMaterials *m = (__bridge RGMaterials *)scene->materials;
        if (!m || !m->sampleEncoder) return true;

        [m->sampleEncoder endEncoding];
        id<MTLCommandBuffer> buffer = m->sampleBuffer;
        id<MTLTexture> resolved = m->sampleResolved;
        m->sampleEncoder = nil;
        m->sampleBuffer = nil;
        m->sampleResolved = nil;
        [buffer commit];
        /* SDL owns its command queue. Resolve before asking SDL to sample the result. */
        [buffer waitUntilCompleted];
        if (buffer.status != MTLCommandBufferStatusCompleted)
            return SDL_SetError("Metal MSAA resolve: %s", buffer.error.localizedDescription.UTF8String);

        MTLPixelFormat fmt = target_format(scene->renderer);
        if (fmt == MTLPixelFormatInvalid) return false;
        id<MTLRenderPipelineState> state = composite_pipeline(m, fmt);
        if (!state || !SDL_FlushRenderer(scene->renderer)) return false;
        id<MTLRenderCommandEncoder> encoder = (__bridge id<MTLRenderCommandEncoder>)
            SDL_GetRenderMetalCommandEncoder(scene->renderer);
        if (!encoder) return SDL_SetError("Missing SDL Metal composite encoder");
        [encoder setViewport:(MTLViewport){0, 0, (double)resolved.width, (double)resolved.height, 0, 1}];
        [encoder setRenderPipelineState:state];
        [encoder setFragmentTexture:resolved atIndex:0];
        [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        return SDL_FlushRenderer(scene->renderer);
    }
}

bool sdl_material_draw(SDLScene *scene, const ZBucketPrimitive *p)
{
    @autoreleasepool {
        RGMaterials *m = (__bridge RGMaterials *)scene->materials;
        if (!m) return SDL_SetError("Material renderer was not initialized");
        const unsigned mode = p->material_flags & 255;
        const bool flat = mode >= 1 && mode <= 5;
        const unsigned selector = (p->material_flags >> 8) & 255;
        const unsigned row = (p->material_flags >> 16) & 255;
        const unsigned shift = (p->material_flags >> 24) & 31;
        const uint16_t uv[] = { p->uv0, p->uv1, p->uv2 };
        const uint16_t shade[] = { p->shade0, p->shade1, p->shade2 };
        id<MTLTexture> page = m->lastPage;
        /* Mode 7 keeps the previous primitive's page. At the start of a list it has none, so it
         * resolves its own tex_base like the textured modes; when that page does not exist (its
         * selector is not a page index), it uses the address bound last, as Glide's texture
         * source persists between frames. */
        if (!flat && (mode != 7 || !page)) {
            uint32_t addr = p->tex_base & 0xffff0000u;
            for (unsigned bits = selector; bits; bits >>= 1) addr += 0x20000;
            const bool crowd = mode == 6 && selector == 8;
            if (crowd && scene->crowd_phase >= 256) addr += 0x20000;
            page = m->pages[@(addr)];
            if (page) {
                m->lastAddr = addr;
                m->hasLastAddr = true;
            } else if (mode == 7 && m->hasLastAddr) {
                page = m->pages[@(m->lastAddr)];
            }
            if (!page) page = m->pages[@0];
            const unsigned offset = crowd && (scene->crowd_phase & 255) == 102 ? 102 : 0;
            for (int i = 0; i < 3; ++i) {
                m->lastUV[i] = { (uv[i] & 255) / 256.f,
                                 ((255 - (uv[i] >> 8) + offset) & 255) / 256.f };
            }
            m->lastPage = page;
        }
        if (!page) page = m->pages[@0];
        /* A mode 7 primitive with no texture bound yet has nothing to draw. */
        if (!flat && !page && mode == 7) return true;
        if (!flat && !page) return SDL_SetError("No base texture page for material %u (tex_base 0x%08x, selector 0x%02x)", mode, (unsigned)p->tex_base, selector);
        const int x[] = { p->x0, p->x1, p->x2 };
        const int y[] = { p->y0, p->y1, p->y2 };
        int width, height;
        SDL_RendererLogicalPresentation presentation;
        if (!SDL_GetRenderLogicalPresentation(scene->renderer, &width, &height, &presentation)) return false;
        SDL_FRect rect;
        if (presentation == SDL_LOGICAL_PRESENTATION_DISABLED) {
            if (!SDL_GetCurrentRenderOutputSize(scene->renderer, &width, &height)) return false;
            rect = {0, 0, (float)width, (float)height};
        } else if (!SDL_GetRenderLogicalPresentationRect(scene->renderer, &rect)) return false;
        if (!width || !height || rect.w <= 0 || rect.h <= 0) return true;
        MaterialVertex v[3];
        for (int i = 0; i < 3; ++i) {
            const int margin = mode == 0 ? 3000 : 2000;
            if (x[i] <= -margin || x[i] >= g_screen_width + margin ||
                y[i] <= -margin || y[i] >= g_screen_height + margin) return true;
            v[i].position = {2.f*x[i]/width - 1.f, 1.f - 2.f*(g_screen_height - y[i])/height};
            v[i].uv = m->lastUV[i];
            v[i].color = {1,1,1,1};
            if (flat) {
                const float gray = mode <= 3 ? 0.f : 160.f / 255.f;
                v[i].color = {gray, gray, gray, mode <= 3 ? 128.f / 255.f : gray};
            } else if (mode == 7) {
                if (row >= 60 || shade[i] >= 128) return SDL_SetError("Invalid mode-7 shade index");
                unsigned index = selector + (m->curves[row][shade[i]] >> shift);
                if (index >= 256) return SDL_SetError("Invalid mode-7 palette index");
                uint16_t rgb = g_palette_rgb555[index];
                v[i].color = { ((rgb >> 10) & 31) * (8.f/255), ((rgb >> 5) & 31) * (8.f/255),
                               (rgb & 31) * (8.f/255), 1 };
            }
        }
        MTLPixelFormat fmt = scene->msaa ? MTLPixelFormatRGBA8Unorm : target_format(scene->renderer);
        if (fmt == MTLPixelFormatInvalid) return false;
        id<MTLRenderPipelineState> state = pipeline(m, fmt, scene->msaa, flat);
        if (!state) return false;
        id<MTLRenderCommandEncoder> encoder;
        if (scene->msaa) {
            if (!begin_sample_batch(m, scene->renderer)) return false;
            encoder = m->sampleEncoder;
        } else {
            if (!SDL_FlushRenderer(scene->renderer)) return false;
            encoder = (__bridge id<MTLRenderCommandEncoder>)SDL_GetRenderMetalCommandEncoder(scene->renderer);
            if (!encoder) return SDL_SetError("Missing SDL Metal frame encoder");
        }
        [encoder setViewport:(MTLViewport){rect.x,rect.y,rect.w,rect.h,0,1}];
        [encoder setRenderPipelineState:state];
        [encoder setVertexBytes:v length:sizeof(v) atIndex:0];
        if (!flat) {
            [encoder setFragmentTexture:page atIndex:0];
            [encoder setFragmentBytes:&mode length:sizeof(mode) atIndex:0];
        }
        [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        return scene->msaa || SDL_FlushRenderer(scene->renderer);
    }
}
