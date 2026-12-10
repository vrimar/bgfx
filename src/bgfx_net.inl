#include <bgfx/c99/bgfx_net.h>

static_assert(BGFX_NET_READ_PENDING == bgfx::ReadCompletion::Pending);
static_assert(BGFX_NET_READ_DONE    == bgfx::ReadCompletion::Done);
static_assert(BGFX_NET_READ_FAILED  == bgfx::ReadCompletion::Failed);

static_assert(BGFX_NET_REFUSAL_UNSPECIFIED          == bgfx::Refusal::Unspecified);
static_assert(BGFX_NET_REFUSAL_HANDLE_LIMIT         == bgfx::Refusal::HandleLimit);
static_assert(BGFX_NET_REFUSAL_SHADER_INVALID       == bgfx::Refusal::ShaderInvalid);
static_assert(BGFX_NET_REFUSAL_SHADER_VERSION       == bgfx::Refusal::ShaderVersion);
static_assert(BGFX_NET_REFUSAL_COMPUTE_UNSUPPORTED  == bgfx::Refusal::ComputeUnsupported);
static_assert(BGFX_NET_REFUSAL_PROGRAM_MISMATCH     == bgfx::Refusal::ProgramMismatch);
static_assert(BGFX_NET_REFUSAL_TEXTURE_DATA_INVALID == bgfx::Refusal::TextureDataInvalid);
static_assert(BGFX_NET_REFUSAL_TEXTURE_UNSUPPORTED  == bgfx::Refusal::TextureUnsupported);
static_assert(BGFX_NET_REFUSAL_TEXTURE_MEMORY_SHORT == bgfx::Refusal::TextureMemoryShort);
static_assert(BGFX_NET_REFUSAL_VIDEO_UNSUPPORTED    == bgfx::Refusal::VideoUnsupported);
static_assert(BGFX_NET_REFUSAL_FRAME_BUFFER_INVALID == bgfx::Refusal::FrameBufferInvalid);
static_assert(BGFX_NET_REFUSAL_NAME_INVALID         == bgfx::Refusal::NameInvalid);
static_assert(BGFX_NET_REFUSAL_INIT_HEADLESS_SIZE   == bgfx::Refusal::InitHeadlessSize);
static_assert(BGFX_NET_REFUSAL_INIT_RENDERER_FAILED == bgfx::Refusal::InitRendererFailed);
static_assert(BGFX_NET_REFUSAL_HANDLE_NOT_LIVE      == bgfx::Refusal::HandleNotLive);
static_assert(BGFX_NET_REFUSAL_READ_NOT_READABLE    == bgfx::Refusal::ReadNotReadable);
static_assert(BGFX_NET_REFUSAL_READ_OUT_OF_RANGE    == bgfx::Refusal::ReadOutOfRange);
static_assert(BGFX_NET_REFUSAL_READ_CAPACITY        == bgfx::Refusal::ReadCapacity);

namespace bgfx
{
	struct NetRefusalRecord
	{
		Refusal::Enum code;
		char message[256];
	};

	static BX_THREAD_LOCAL NetRefusalRecord s_netRefusal;

	void netRefuse(Refusal::Enum _code, const char* _format, ...)
	{
		s_netRefusal.code = _code;

		va_list argList;
		va_start(argList, _format);
		bx::vsnprintf(s_netRefusal.message, BX_COUNTOF(s_netRefusal.message), _format, argList);
		va_end(argList);
	}

	void netRefuse(const bx::Error& _err)
	{
		const Refusal::Enum code = _err == BGFX_ERROR_TEXTURE_VALIDATION      ? Refusal::TextureUnsupported
			:                      _err == BGFX_ERROR_FRAME_BUFFER_VALIDATION ? Refusal::FrameBufferInvalid
			:                      _err == BGFX_ERROR_IDENTIFIER_VALIDATION   ? Refusal::NameInvalid
			:                      _err == BGFX_ERROR_VIDEO_CODEC_VALIDATION  ? Refusal::VideoUnsupported
			:                                                                   Refusal::Unspecified
			;

		s_netRefusal.code = code;
		bx::strCopy(s_netRefusal.message, BX_COUNTOF(s_netRefusal.message), _err.getMessage() );
	}

	bool netCheckShaderUniforms(const Context& _ctx, const bx::MemoryReader& _reader, uint32_t _magic, uint16_t _count)
	{
		bx::MemoryReader reader(_reader.getDataPtr(), uint32_t(_reader.remaining() ) );
		bx::Error err;

		const uint32_t numFree = _ctx.m_uniformHandle.getMaxHandles() - _ctx.m_uniformHandle.getNumHandles();
		uint32_t* added = (uint32_t*)BX_STACK_ALLOC(bx::max<uint32_t>(1, bx::min<uint32_t>(_count, numFree) ) * sizeof(uint32_t) );
		uint32_t numAdded = 0;

		for (uint32_t ii = 0; ii < _count; ++ii)
		{
			uint8_t nameSize = 0;
			bx::read(&reader, nameSize, &err);

			char name[256];
			bx::read(&reader, &name, nameSize, &err);
			name[nameSize] = '\0';

			uint8_t type = 0;
			bx::read(&reader, type, &err);
			type &= ~kUniformMask;

			readUniformNum(&reader, _magic, &err);

			uint16_t regIndex, regCount;
			bx::read(&reader, regIndex, &err);
			bx::read(&reader, regCount, &err);

			if (!isShaderVerLess(_magic, 8) )
			{
				uint8_t texComponent, texDimension;
				bx::read(&reader, texComponent, &err);
				bx::read(&reader, texDimension, &err);
			}

			if (!isShaderVerLess(_magic, 10) )
			{
				uint16_t texFormat;
				bx::read(&reader, texFormat, &err);
			}

			if (!err.isOk() )
			{
				BGFX_NET_REFUSE(Refusal::ShaderInvalid, "Corrupted shader binary!");
				return false;
			}

			if (PredefinedUniform::Count != nameToPredefinedUniformEnum(name)
			||  UniformType::End == UniformType::Enum(type) )
			{
				continue;
			}

			bx::Error nameErr;
			isIdentifierValid(name, &nameErr);
			if (!nameErr.isOk() )
			{
				netRefuse(nameErr);
				return false;
			}

			const uint32_t hash = bx::hash<bx::HashMurmur2A>(bx::StringView(name) );
			bool exists = kInvalidHandle != _ctx.m_uniformHashMap.find(hash);
			for (uint32_t jj = 0; jj < numAdded && !exists; ++jj)
			{
				exists = added[jj] == hash;
			}

			if (!exists)
			{
				if (numAdded == numFree)
				{
					BGFX_NET_REFUSE(Refusal::HandleLimit, "Failed to allocate uniform handle.");
					return false;
				}

				added[numAdded++] = hash;
			}
		}

		return true;
	}

	ShaderHandle netRefuseShader(Context& _ctx, ShaderHandle _handle, const UniformHandle* _uniforms, uint16_t _num, const Memory* _mem)
	{
		for (uint16_t ii = 0; ii < _num; ++ii)
		{
			_ctx.destroyUniform(_uniforms[ii]);
		}

		_ctx.m_shaderHashMap.removeByHandle(_handle.idx);
		_ctx.m_shaderRef.release(_handle.idx);
		_ctx.m_shaderHandle.free(_handle.idx);
		release(_mem);

		return BGFX_INVALID_HANDLE;
	}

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
			BGFX_NET_REFUSE(Refusal::HandleNotLive, "bgfx_net_read_texture: invalid or destroyed handle, or NULL pointer.");
			return 0;
		}

		const TextureRef& ref = _ctx.m_textureRef[_src.handle.idx];

		if (!ref.isReadBack() )
		{
			BGFX_NET_REFUSE(Refusal::ReadNotReadable, "bgfx_net_read_texture: texture %d isn't BGFX_TEXTURE_READ_BACK.", _src.handle.idx);
			return 0;
		}

		if (_src.mip >= ref.m_numMips)
		{
			BGFX_NET_REFUSE(Refusal::ReadOutOfRange, "bgfx_net_read_texture: mip %d is past the texture's %d mips.", _src.mip, ref.m_numMips);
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
			BGFX_NET_REFUSE(Refusal::ReadOutOfRange, "bgfx_net_read_texture: region doesn't cover one whole %dx%d mip of %d layers or slices.", width, height, numLayers);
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
			BGFX_NET_REFUSE(Refusal::ReadCapacity, "bgfx_net_read_texture: capacity %d is smaller than the %" PRIu64 " bytes a mip of texture %d needs.", _capacity, needed, _src.handle.idx);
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
			BGFX_NET_REFUSE(Refusal::HandleNotLive, "bgfx_net_read_buffer: invalid handle or NULL pointer.");
			return 0;
		}

		const BufferRef ref = _ctx.getBufferRef("bgfx_net_read_buffer", _src.handle);

		if (!isBufferReadable(ref.m_flags) )
		{
			BGFX_NET_REFUSE(Refusal::ReadNotReadable, "bgfx_net_read_buffer: buffer %d has no BGFX_BUFFER_COMPUTE_* or BGFX_BUFFER_DRAW_INDIRECT flag.", _src.handle.idx);
			return 0;
		}

		if (_src.offset > ref.m_size)
		{
			BGFX_NET_REFUSE(Refusal::ReadOutOfRange, "bgfx_net_read_buffer: offset %d is past the buffer's %d bytes.", _src.offset, ref.m_size);
			return 0;
		}

		const uint32_t size = bx::min(0 == _src.size ? UINT32_MAX : _src.size, ref.m_size - _src.offset);

		if (_capacity < size)
		{
			BGFX_NET_REFUSE(Refusal::ReadCapacity, "bgfx_net_read_buffer: capacity %d is smaller than the %d bytes read.", _capacity, size);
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

	static uint32_t netDestroyFrameBuffer(Context& _ctx, FrameBufferHandle _handle, TextureHandle* _released, uint32_t _capacity)
	{
		BGFX_MUTEX_SCOPE(_ctx.m_resourceApiLock);

		if (!isValid(_handle)
		||  !_ctx.m_frameBufferHandle.isValid(_handle.idx)
		||  _ctx.m_submit->m_freeFrameBuffer.isQueued(_handle) )
		{
			BX_TRACE("bgfx_net_destroy_frame_buffer: invalid or destroyed handle.");
			return 0;
		}

		TextureHandle attached[BGFX_CONFIG_MAX_FRAME_BUFFER_ATTACHMENTS];
		uint32_t numAttached = 0;

		const FrameBufferRef& fbr = _ctx.m_frameBufferRef[_handle.idx];
		if (!fbr.m_window)
		{
			for (uint32_t ii = 0; ii < BX_COUNTOF(fbr.un.m_th); ++ii)
			{
				const TextureHandle th = fbr.un.m_th[ii];
				bool listed = !isValid(th);
				for (uint32_t jj = 0; jj < numAttached && !listed; ++jj)
				{
					listed = attached[jj].idx == th.idx;
				}

				if (!listed)
				{
					attached[numAttached++] = th;
				}
			}
		}

		_ctx.destroyFrameBuffer(_handle);

		uint32_t numReleased = 0;
		for (uint32_t ii = 0; ii < numAttached && numReleased < _capacity; ++ii)
		{
			if (0 == _ctx.m_textureRef[attached[ii].idx].m_refCount)
			{
				_released[numReleased++] = attached[ii];
			}
		}

		return numReleased;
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

BGFX_C_API uint32_t bgfx_net_destroy_frame_buffer(bgfx_frame_buffer_handle_t _handle, bgfx_texture_handle_t* _released, uint32_t _capacity)
{
	if (NULL == bgfx::s_ctx)
	{
		return 0;
	}

	const bgfx::FrameBufferHandle handle = { _handle.idx };
	return bgfx::netDestroyFrameBuffer(*bgfx::s_ctx, handle, (bgfx::TextureHandle*)_released, _capacity);
}

BGFX_C_API void bgfx_net_release(const bgfx_memory_t* _mem)
{
	bgfx::release( (const bgfx::Memory*)_mem);
}

BGFX_C_API uint32_t bgfx_net_take_refusal(char* _message, uint32_t _capacity)
{
	bgfx::NetRefusalRecord& record = bgfx::s_netRefusal;
	const uint32_t code = record.code;

	if (NULL != _message
	&&  0 != _capacity)
	{
		bx::strCopy(_message, int32_t(bx::min<uint32_t>(_capacity, INT32_MAX) ), bgfx::Refusal::Unspecified == code ? "" : record.message);
	}

	record.code = bgfx::Refusal::Unspecified;
	return code;
}
