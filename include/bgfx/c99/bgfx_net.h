#ifndef BGFX_NET_H_HEADER_GUARD
#define BGFX_NET_H_HEADER_GUARD

#include "bgfx.h"

#define BGFX_NET_READ_PENDING UINT32_C(0)
#define BGFX_NET_READ_DONE    UINT32_C(1)
#define BGFX_NET_READ_FAILED  UINT32_C(2)

#define BGFX_NET_REFUSAL_UNSPECIFIED          UINT32_C(0)  //!< Nothing recorded: no refusal, or a site the fork doesn't patch.
#define BGFX_NET_REFUSAL_HANDLE_LIMIT         UINT32_C(1)  //!< A `BGFX_CONFIG_MAX_*` handle pool is full.
#define BGFX_NET_REFUSAL_SHADER_INVALID       UINT32_C(2)  //!< Unreadable or garbled shader binary.
#define BGFX_NET_REFUSAL_SHADER_VERSION       UINT32_C(3)  //!< Shader built by a shaderc older than binary version 12.
#define BGFX_NET_REFUSAL_COMPUTE_UNSUPPORTED  UINT32_C(4)  //!< Compute shader on a renderer without compute.
#define BGFX_NET_REFUSAL_PROGRAM_MISMATCH     UINT32_C(5)  //!< Vertex output doesn't match fragment input, or sampler dimensions differ.
#define BGFX_NET_REFUSAL_TEXTURE_DATA_INVALID UINT32_C(6)  //!< Texture data bimg can't parse.
#define BGFX_NET_REFUSAL_TEXTURE_UNSUPPORTED  UINT32_C(7)  //!< Texture size, format or flags the renderer doesn't support.
#define BGFX_NET_REFUSAL_TEXTURE_MEMORY_SHORT UINT32_C(8)  //!< Texture upload smaller than the texture's storage.
#define BGFX_NET_REFUSAL_VIDEO_UNSUPPORTED    UINT32_C(9)  //!< No decoder for the codec, or a stream it can't decode.
#define BGFX_NET_REFUSAL_FRAME_BUFFER_INVALID UINT32_C(10) //!< Attachments `bgfx_is_frame_buffer_valid` refuses.
#define BGFX_NET_REFUSAL_NAME_INVALID         UINT32_C(11) //!< Uniform name that isn't a valid identifier.
#define BGFX_NET_REFUSAL_INIT_HEADLESS_SIZE   UINT32_C(12) //!< Headless init given a back buffer size.
#define BGFX_NET_REFUSAL_INIT_RENDERER_FAILED UINT32_C(13) //!< No renderer initialized.
#define BGFX_NET_REFUSAL_HANDLE_NOT_LIVE      UINT32_C(14) //!< Read source that isn't live.
#define BGFX_NET_REFUSAL_READ_NOT_READABLE    UINT32_C(15) //!< Read source created without read back, compute or indirect flags.
#define BGFX_NET_REFUSAL_READ_OUT_OF_RANGE    UINT32_C(16) //!< Read mip, layer, region or offset outside the source.
#define BGFX_NET_REFUSAL_READ_CAPACITY        UINT32_C(17) //!< Read destination smaller than the data.

/**
 * Read back one whole mip of one layer, cube face or 3D slice, with every
 * precondition checked in release builds.
 *
 * Refused, returning 0 and queueing nothing, when the handle isn't live, the
 * texture wasn't created with `BGFX_TEXTURE_READ_BACK`, the mip or layer is
 * out of range, the region doesn't cover the whole mip, or `_capacity` is
 * smaller than the mip in either the requested or the stored format.
 *
 * @param[in] _src Texture region; `z` selects the layer, cube face or slice.
 * @param[out] _data Destination, at least `_capacity` bytes.
 * @param[in] _capacity Size of `_data` in bytes.
 * @param[out] _completion Set to `BGFX_NET_READ_PENDING` when queued, then to
 *   `BGFX_NET_READ_DONE` once `_data` holds the result, or to
 *   `BGFX_NET_READ_FAILED` when the backend couldn't read it or bgfx shut
 *   down first. Nothing writes `_data` or `_completion` after shutdown.
 *
 * @returns Frame number at which the read is due, or 0 when refused.
 */
BGFX_C_API uint32_t bgfx_net_read_texture(const bgfx_texture_region_t* _src, void* _data, uint32_t _capacity, uint32_t* _completion);

/**
 * Read back a buffer region, with every precondition checked in release builds.
 *
 * Refused, returning 0 and queueing nothing, when the handle isn't live, the
 * buffer wasn't created with a `BGFX_BUFFER_COMPUTE_*` flag or
 * `BGFX_BUFFER_DRAW_INDIRECT`, `offset` is past its end, or `_capacity` is
 * smaller than the bytes read. A `size` past the end is truncated.
 *
 * @param[in] _src Buffer region; a `size` of 0 reads to the end of the buffer.
 * @param[out] _data Destination, at least `_capacity` bytes.
 * @param[in] _capacity Size of `_data` in bytes.
 * @param[out] _completion As for `bgfx_net_read_texture`.
 *
 * @returns Frame number at which the read is due, or 0 when refused.
 */
BGFX_C_API uint32_t bgfx_net_read_buffer(const bgfx_buffer_region_t* _src, void* _data, uint32_t _capacity, uint32_t* _completion);

/**
 * Frame number at which work submitted now is due: what `bgfx_net_read_*`
 * return for a read queued now, and when bgfx is done with a pointer passed
 * to `bgfx_set_uniform_ref` now.
 *
 * @returns Due frame number, or 0 before init.
 */
BGFX_C_API uint32_t bgfx_net_due_frame(void);

/**
 * Destroy a frame buffer and report which of its textures went with it: those
 * whose last reference it held, because it owned them or every other holder
 * had let go.
 *
 * Refused, returning 0 and destroying nothing, when the handle isn't live.
 *
 * @param[in] _handle Frame buffer handle.
 * @param[out] _released Textures destroyed with the frame buffer.
 * @param[in] _capacity Number of handles `_released` holds;
 *   `BGFX_CONFIG_MAX_FRAME_BUFFER_ATTACHMENTS` always suffices.
 *
 * @returns Number of handles written to `_released`.
 */
BGFX_C_API uint32_t bgfx_net_destroy_frame_buffer(bgfx_frame_buffer_handle_t _handle, bgfx_texture_handle_t* _released, uint32_t _capacity);

/**
 * Release a memory block that was never handed to bgfx, calling its release
 * function if it is a reference.
 *
 * @param[in] _mem Block from `bgfx_alloc`, `bgfx_copy` or `bgfx_make_ref*`.
 */
BGFX_C_API void bgfx_net_release(const bgfx_memory_t* _mem);

/**
 * Take why bgfx last refused a create, init or `bgfx_net_read_*` call on the
 * calling thread, and clear it. Nothing is recorded while calls succeed.
 *
 * @param[out] _message Receives bgfx's message, NUL-terminated and cut to
 *   `_capacity`; may be NULL.
 * @param[in] _capacity Size of `_message` in bytes; 256 always suffices.
 *
 * @returns One of `BGFX_NET_REFUSAL_*`; `BGFX_NET_REFUSAL_UNSPECIFIED` when
 *   nothing was recorded since the last take.
 */
BGFX_C_API uint32_t bgfx_net_take_refusal(char* _message, uint32_t _capacity);

#endif // BGFX_NET_H_HEADER_GUARD
