#ifndef BGFX_NET_P_H_HEADER_GUARD
#define BGFX_NET_P_H_HEADER_GUARD

namespace bgfx
{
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

} // namespace bgfx

#endif // BGFX_NET_P_H_HEADER_GUARD
