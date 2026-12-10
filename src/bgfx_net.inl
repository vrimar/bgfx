#include <bgfx/c99/bgfx_net.h>

static_assert(BGFX_NET_READ_PENDING == bgfx::ReadCompletion::Pending);
static_assert(BGFX_NET_READ_DONE    == bgfx::ReadCompletion::Done);
static_assert(BGFX_NET_READ_FAILED  == bgfx::ReadCompletion::Failed);

namespace bgfx
{
	static uint32_t netDueFrame(const Context& _ctx)
	{
		return _ctx.m_submit->m_frameNum + 2;
	}

	static uint32_t netReadTexture(Context& _ctx, const TextureRegion& _src, void* _data, uint32_t _capacity, uint32_t* _completion)
	{
		BGFX_MUTEX_SCOPE(_ctx.m_resourceApiLock);

		if (NULL == _data
		||  NULL == _completion
		||  !isValid(_src.handle)
		||  !_ctx.m_textureHandle.isValid(_src.handle.idx)
		||  0 == _ctx.m_textureRef[_src.handle.idx].m_refCount)
		{
			BX_TRACE("bgfx_net_read_texture: invalid or destroyed handle, or NULL pointer.");
			return 0;
		}

		const TextureRef& ref = _ctx.m_textureRef[_src.handle.idx];

		if (!ref.isReadBack() )
		{
			BX_TRACE("bgfx_net_read_texture: texture %d isn't BGFX_TEXTURE_READ_BACK.", _src.handle.idx);
			return 0;
		}

		if (_src.mip >= ref.m_numMips)
		{
			BX_TRACE("bgfx_net_read_texture: mip %d is past the texture's %d mips.", _src.mip, ref.m_numMips);
			return 0;
		}

		const uint32_t width  = bx::max<uint32_t>(1, ref.m_width  >> _src.mip);
		const uint32_t height = bx::max<uint32_t>(1, ref.m_height >> _src.mip);
		const uint32_t numLayers = ref.m_cubeMap
			? 6 * ref.m_numLayers
			: ref.m_numLayers > 1
			? ref.m_numLayers
			: bx::max<uint32_t>(1, ref.m_depth >> _src.mip)
			;

		const bool wholeMip = true
			&& 0 == _src.x
			&& 0 == _src.y
			&& (0 == _src.width  || width  == _src.width )
			&& (0 == _src.height || height == _src.height)
			&& (0 == _src.depth  || 1      == _src.depth )
			;

		if (!wholeMip
		||  _src.z >= numLayers)
		{
			BX_TRACE("bgfx_net_read_texture: region doesn't cover one whole %dx%d mip of %d layers or slices.", width, height, numLayers);
			return 0;
		}

		bimg::ImageContainer imageContainer;
		bx::memSet(&imageContainer, 0, sizeof(imageContainer) );
		imageContainer.m_format    = bimg::TextureFormat::Enum(ref.m_format);
		imageContainer.m_width     = ref.m_width;
		imageContainer.m_height    = ref.m_height;
		imageContainer.m_depth     = ref.m_depth;
		imageContainer.m_numLayers = ref.m_numLayers;
		imageContainer.m_numMips   = ref.m_numMips;
		imageContainer.m_cubeMap   = ref.m_cubeMap;

		const TextureFormat::Enum stored = getViableTextureFormat(imageContainer);

		const uint64_t needed = bx::max(
			  calcReadSize(TextureFormat::Enum(ref.m_format), width, height)
			, calcReadSize(stored, width, height)
			);

		if (_capacity < needed)
		{
			BX_TRACE("bgfx_net_read_texture: capacity %d is smaller than the %" PRIu64 " bytes a mip of texture %d needs.", _capacity, needed, _src.handle.idx);
			return 0;
		}

		bx::atomicStore<uint32_t>(_completion, ReadCompletion::Pending);

		CommandBuffer& cmdbuf = _ctx.getCommandBuffer(CommandBuffer::ReadTexture);
		cmdbuf.write(_src.handle);
		cmdbuf.write(_data);
		cmdbuf.write(_capacity);
		cmdbuf.write(_src.z);
		cmdbuf.write(_src.mip);
		cmdbuf.write(_completion);
		return netDueFrame(_ctx);
	}

	static bool isBufferHandleLive(Context& _ctx, BufferHandle _handle)
	{
		switch (_handle.type)
		{
		case BufferHandle::DynamicIndexBuffer:
			return _ctx.m_dynamicIndexBufferHandle.isValid(_handle.idx)
				&& !_ctx.m_freeDynamicIndexBuffer.isQueued(DynamicIndexBufferHandle{_handle.idx})
				;

		case BufferHandle::DynamicVertexBuffer:
			return _ctx.m_dynamicVertexBufferHandle.isValid(_handle.idx)
				&& !_ctx.m_freeDynamicVertexBuffer.isQueued(DynamicVertexBufferHandle{_handle.idx})
				;

		case BufferHandle::IndexBuffer:
			return _ctx.m_indexBufferHandle.isValid(_handle.idx)
				&& !_ctx.m_submit->m_freeIndexBuffer.isQueued(IndexBufferHandle{_handle.idx})
				;

		case BufferHandle::IndirectBuffer:
		case BufferHandle::VertexBuffer:
			return _ctx.m_vertexBufferHandle.isValid(_handle.idx)
				&& !_ctx.m_submit->m_freeVertexBuffer.isQueued(VertexBufferHandle{_handle.idx})
				;

		default:
			return false;
		}
	}

	static uint32_t netReadBuffer(Context& _ctx, const BufferRegion& _src, void* _data, uint32_t _capacity, uint32_t* _completion)
	{
		BGFX_MUTEX_SCOPE(_ctx.m_resourceApiLock);

		if (NULL == _data
		||  NULL == _completion
		||  !isBufferHandleLive(_ctx, _src.handle) )
		{
			BX_TRACE("bgfx_net_read_buffer: invalid handle or NULL pointer.");
			return 0;
		}

		const BufferRef ref = _ctx.getBufferRef("bgfx_net_read_buffer", _src.handle);

		if (!isBufferReadable(ref.m_flags) )
		{
			BX_TRACE("bgfx_net_read_buffer: buffer %d has no BGFX_BUFFER_COMPUTE_* or BGFX_BUFFER_DRAW_INDIRECT flag.", _src.handle.idx);
			return 0;
		}

		if (_src.offset > ref.m_size)
		{
			BX_TRACE("bgfx_net_read_buffer: offset %d is past the buffer's %d bytes.", _src.offset, ref.m_size);
			return 0;
		}

		const uint32_t size = bx::min(0 == _src.size ? UINT32_MAX : _src.size, ref.m_size - _src.offset);

		if (_capacity < size)
		{
			BX_TRACE("bgfx_net_read_buffer: capacity %d is smaller than the %d bytes read.", _capacity, size);
			return 0;
		}

		if (0 == size)
		{
			bx::atomicStore<uint32_t>(_completion, ReadCompletion::Done);
			return netDueFrame(_ctx);
		}

		bx::atomicStore<uint32_t>(_completion, ReadCompletion::Pending);

		CommandBuffer& cmdbuf = _ctx.getCommandBuffer(CommandBuffer::ReadBuffer);
		cmdbuf.write(ref.m_handle);
		cmdbuf.write(_data);
		cmdbuf.write(ref.m_offset + _src.offset);
		cmdbuf.write(size);
		cmdbuf.write(_completion);
		return netDueFrame(_ctx);
	}

} // namespace bgfx

BGFX_C_API uint32_t bgfx_net_read_texture(const bgfx_texture_region_t* _src, void* _data, uint32_t _capacity, uint32_t* _completion)
{
	if (NULL == bgfx::s_ctx)
	{
		return 0;
	}

	const bgfx::TextureRegion& src = *(const bgfx::TextureRegion*)_src;
	return bgfx::netReadTexture(*bgfx::s_ctx, src, _data, _capacity, _completion);
}

BGFX_C_API uint32_t bgfx_net_read_buffer(const bgfx_buffer_region_t* _src, void* _data, uint32_t _capacity, uint32_t* _completion)
{
	if (NULL == bgfx::s_ctx)
	{
		return 0;
	}

	const bgfx::BufferRegion& src = *(const bgfx::BufferRegion*)_src;
	return bgfx::netReadBuffer(*bgfx::s_ctx, src, _data, _capacity, _completion);
}

BGFX_C_API uint32_t bgfx_net_due_frame(void)
{
	if (NULL == bgfx::s_ctx)
	{
		return 0;
	}

	BGFX_MUTEX_SCOPE(bgfx::s_ctx->m_resourceApiLock);
	return bgfx::netDueFrame(*bgfx::s_ctx);
}
