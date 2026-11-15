#include <cstdlib>
#include <cstring>
#include "../game/ccxac/ccxac_common.h"
#include "ccxac_screenshot.h"

// Include stb_image_write for JPEG compression
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBIW_MALLOC(sz)        malloc(sz)
#define STBIW_REALLOC(p,newsz)  realloc(p,newsz)
#define STBIW_FREE(p)           free(p)
#include "../game/ccxac/ccxac_stb_image_write.h"

namespace ccxac {

///////////////////////////////////////////////////////////////////////////////

// Callback context for in-memory JPEG writing
typedef struct {
    unsigned char* buffer;
    int size;
    int capacity;
} JpegWriteContext;

// Callback function for stbi_write_jpg_to_func
static void jpegWriteCallback( void* context, void* data, int size ) {
    JpegWriteContext* ctx = (JpegWriteContext*)context;
    
    // Expand buffer if needed
    while ( ctx->size + size > ctx->capacity ) {
        int newCapacity = ctx->capacity * 2;
        unsigned char* newBuffer = (unsigned char*)realloc( ctx->buffer, newCapacity );
        if ( !newBuffer ) {
            // realloc failed - mark size as -1 to indicate error
            // Caller will check for this and free the original buffer
            ctx->size = -1;
            return;
        }
        ctx->buffer = newBuffer;
        ctx->capacity = newCapacity;
    }
    
    // Copy data to buffer
    memcpy( ctx->buffer + ctx->size, data, size );
    ctx->size += size;
}

///////////////////////////////////////////////////////////////////////////////

unsigned char* Screenshot::compressRawToJpeg( const unsigned char* rawData, int width, int height, 
                                               int channels, int quality, int* outSize ) {
    if ( !rawData || !outSize || width <= 0 || height <= 0 || channels < 3 ) {
        return NULL;
    }
    
    *outSize = 0;
    
    // Initialize output buffer context
    JpegWriteContext ctx;
    ctx.capacity = width * height;  // Start with reasonable estimate (JPEG is usually ~10% of raw)
    if ( ctx.capacity < 4096 ) ctx.capacity = 4096;  // Minimum 4KB
    ctx.buffer = (unsigned char*)malloc( ctx.capacity );
    ctx.size = 0;
    
    if ( !ctx.buffer ) {
        return NULL;
    }
    
    // Use callback-based JPEG writing (in-memory)
    // stb_image_write expects RGB data (3 channels) or RGBA (4 channels)
    int success = stbi_write_jpg_to_func( jpegWriteCallback, &ctx, width, height, channels, rawData, quality );
    
    // Check for callback errors (size = -1 indicates realloc failure)
    if ( !success || ctx.size <= 0 ) {
        if ( ctx.buffer ) {
            free( ctx.buffer );
        }
        return NULL;
    }
    
    *outSize = ctx.size;
    return ctx.buffer;
}

///////////////////////////////////////////////////////////////////////////////

} // namespace ccxac
