#ifndef BGFX_NET_P_H_HEADER_GUARD
#define BGFX_NET_P_H_HEADER_GUARD

#define BGFX_NET_REFUSE(_code, _format, ...)                \
	BX_MACRO_BLOCK_BEGIN                                    \
		BX_TRACE(_format, ##__VA_ARGS__);                   \
		bgfx::netRefuse(_code, "" _format, ##__VA_ARGS__);  \
	BX_MACRO_BLOCK_END

#define BGFX_NET_REFUSE_UNLESS(_condition, _code, _format, ...) \
	BX_MACRO_BLOCK_BEGIN                                        \
		if (!BX_IGNORE_C4127(_condition) )                      \
		{                                                       \
			BGFX_NET_REFUSE(_code, _format, ##__VA_ARGS__);     \
		}                                                       \
	BX_MACRO_BLOCK_END

namespace bgfx
{
	struct Context;

	void release(const Memory* _mem);

	struct Refusal
	{
		enum Enum : uint32_t
		{
			Unspecified,
			HandleLimit,
			ShaderInvalid,
			ShaderVersion,
			ComputeUnsupported,
			ProgramMismatch,
			TextureDataInvalid,
			TextureUnsupported,
			TextureMemoryShort,
			VideoUnsupported,
			FrameBufferInvalid,
			NameInvalid,
			InitHeadlessSize,
			InitRendererFailed,
			HandleNotLive,
			ReadNotReadable,
			ReadOutOfRange,
			ReadCapacity,
		};
	};

	void netRefuse(Refusal::Enum _code, const char* _format, ...);

	void netRefuse(const bx::Error& _err);

	bool netCheckShaderUniforms(const Context& _ctx, const bx::MemoryReader& _reader, uint32_t _magic, uint16_t _count);

	ShaderHandle netRefuseShader(Context& _ctx, ShaderHandle _handle, const UniformHandle* _uniforms, uint16_t _num, const Memory* _mem);

	inline FrameBufferHandle netCreateOwningFrameBuffer(TextureHandle _texture)
	{
		if (!isValid(_texture) )
		{
			return BGFX_INVALID_HANDLE;
		}

		const FrameBufferHandle handle = createFrameBuffer(1, &_texture, true);
		if (!isValid(handle) )
		{
			destroy(_texture);
		}

		return handle;
	}

	struct ReadCompletion
	{
		enum Enum : uint32_t
		{
			Pending,
			Done,
			Failed,
		};
	};

	inline void completeRead(uint32_t* _completion, ReadCompletion::Enum _status)
	{
		if (NULL != _completion
		&&  ReadCompletion::Pending != _status)
		{
			bx::atomicStore<uint32_t>(_completion, _status);
		}
	}

	inline uint64_t calcReadSize(TextureFormat::Enum _format, uint32_t _width, uint32_t _height)
	{
		const bimg::ImageBlockInfo& blockInfo = bimg::getBlockInfo(bimg::TextureFormat::Enum(_format) );
		const uint32_t blockWidth  = bx::max<uint32_t>(1, blockInfo.blockWidth);
		const uint32_t blockHeight = bx::max<uint32_t>(1, blockInfo.blockHeight);
		const uint64_t blocksX = bx::max<uint32_t>(blockInfo.minBlockX, (_width  + blockWidth  - 1) / blockWidth );
		const uint64_t blocksY = bx::max<uint32_t>(blockInfo.minBlockY, (_height + blockHeight - 1) / blockHeight);
		return blocksX * blocksY * blockInfo.blockSize;
	}

	inline bool readFits(TextureFormat::Enum _format, uint32_t _width, uint32_t _height, uint8_t _numMips, uint8_t _mip, uint32_t _capacity)
	{
		return _mip < _numMips
			&& calcReadSize(_format, bx::max<uint32_t>(1, _width >> _mip), bx::max<uint32_t>(1, _height >> _mip) ) <= _capacity
			;
	}

	inline bool releaseShortTextureMemory(const Memory* _mem, uint64_t _storageSize, const char* _func)
	{
		if (NULL == _mem)
		{
			return false;
		}

		BX_ASSERT(_storageSize == _mem->size
			, "%s: Texture storage size doesn't match passed memory size (storage size: %" PRIu64 ", memory size: %d)"
			, _func
			, _storageSize
			, _mem->size
			);

		if (_mem->size >= _storageSize)
		{
			return false;
		}

		BGFX_NET_REFUSE(Refusal::TextureMemoryShort, "%s: Texture memory (%d bytes) is smaller than its storage (%" PRIu64 " bytes); texture not created."
			, _func
			, _mem->size
			, _storageSize
			);
		release(_mem);

		return true;
	}

} // namespace bgfx

#endif // BGFX_NET_P_H_HEADER_GUARD
