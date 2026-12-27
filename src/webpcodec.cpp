#include "webpcodec.h"
#include "webpuids.hrh"

const TInt KRiffHeaderSize = 12;
const TInt KReadChunkSize = 0x10000;

// Like other browsers, show frames without a sensible duration for 100 ms.
const TInt KShortestValidDelayMs = 11;
const TInt KDefaultDelayMs = 100;

// The browser turns delays below 51 ms into 100 ms, so shorter frames are merged.
const TInt KMergeBelowMs = 50;
const TInt KMinDelayMs = 52;

// The browser keeps every decoded frame. Animations above this limit show their first frame only.
const TInt64 KMaxDecodedAnimationSize = 24 * 1024 * 1024;
const TInt KOpaqueBytesPerPixel = 2;	// EColor64K
const TInt KAlphaBytesPerPixel = 5;		// EColor16MA and an EGray256 mask

const TInt KTwipsPerPixelAt96Dpi = 15;

static void LeaveIfStatusErrorL(VP8StatusCode aStatus)
	{
	switch (aStatus)
		{
		case VP8_STATUS_OK:
			return;
		case VP8_STATUS_OUT_OF_MEMORY:
			User::Leave(KErrNoMemory);
		case VP8_STATUS_UNSUPPORTED_FEATURE:
			User::Leave(KErrNotSupported);
		default:
			User::Leave(KErrCorrupt);
		}
	}

static void DeleteDemuxer(TAny* aDemuxer)
	{
	WebPDemuxDelete(static_cast<WebPDemuxer*>(aDemuxer));
	}

static inline TUint Blend(TUint aColor, TUint aBackground, TUint aAlpha)
	{
	return (aColor * aAlpha + aBackground * (255 - aAlpha) + 127) / 255;
	}

// ---------------------------------------------------------------------------

CWebpReadCodec* CWebpReadCodec::NewL(HBufC8* aFile)
	{
	CleanupStack::PushL(aFile);
	CWebpReadCodec* self = new (ELeave) CWebpReadCodec;
	CleanupStack::Pop(aFile);
	CleanupStack::PushL(self);
	self->ConstructL(aFile);
	CleanupStack::Pop(self);
	return self;
	}

CWebpReadCodec::CWebpReadCodec()
	{
	}

CWebpReadCodec::~CWebpReadCodec()
	{
	WebPAnimDecoderDelete(iAnimDecoder);
	iFrames.Close();
	delete iFile;
	}

void CWebpReadCodec::ConstructL(HBufC8* aFile)
	{
	iFile = aFile;
	CImageReadCodec::ConstructL();
	iData.bytes = iFile->Ptr();
	iData.size = iFile->Length();

	WebPBitstreamFeatures features;
	LeaveIfStatusErrorL(WebPGetFeatures(iData.bytes, iData.size, &features));
	iCanvasSize.SetSize(features.width, features.height);
	iHasAlpha = features.has_alpha;
	iAnimated = features.has_animation;

	if (iAnimated)
		{
		ScanAnimationL();
		}
	else
		{
		TOutputFrame frame = {1, 0};
		iFrames.AppendL(frame);
		}
	}

void CWebpReadCodec::ScanAnimationL()
	{
	WebPDemuxer* demuxer = WebPDemux(&iData);
	if (!demuxer)
		User::Leave(KErrCorrupt);
	CleanupStack::PushL(TCleanupItem(DeleteDemuxer, demuxer));

	TOutputFrame frame = {0, 0};
	TBool opaque = ETrue;
	TBool cleared = ETrue;	// part of the canvas may be transparent unless this frame covers all of it
	WebPIterator it;
	TBool more = WebPDemuxGetFrame(demuxer, 1, &it);
	while (more)
		{
		const TBool replacesAll = !it.has_alpha && it.x_offset == 0 && it.y_offset == 0
			&& it.width == iCanvasSize.iWidth && it.height == iCanvasSize.iHeight;
		if ((cleared && !replacesAll) || (it.has_alpha && it.blend_method == WEBP_MUX_NO_BLEND))
			opaque = EFalse;
		cleared = it.dispose_method == WEBP_MUX_DISPOSE_BACKGROUND;

		frame.iSourceEnd = it.frame_num;
		frame.iDelayMs += it.duration < KShortestValidDelayMs ? KDefaultDelayMs : it.duration;
		more = WebPDemuxNextFrame(&it);
		if (frame.iDelayMs >= KMergeBelowMs)
			{
			frame.iDelayMs = Max(frame.iDelayMs, KMinDelayMs);
			iFrames.AppendL(frame);
			frame.iDelayMs = 0;
			}
		}
	WebPDemuxReleaseIterator(&it);
	CleanupStack::PopAndDestroy();	// demuxer

	if (frame.iSourceEnd == 0)
		User::Leave(KErrCorrupt);
	if (frame.iDelayMs > 0)
		{
		// The last frames are too short for a frame of their own.
		if (iFrames.Count() == 0)
			{
			frame.iDelayMs = KMinDelayMs;
			iFrames.AppendL(frame);
			}
		else
			{
			TOutputFrame& last = iFrames[iFrames.Count() - 1];
			last.iSourceEnd = frame.iSourceEnd;
			last.iDelayMs += frame.iDelayMs;
			}
		}
	iHasAlpha = !opaque;

	const TInt64 frameSize = TInt64(iCanvasSize.iWidth) * iCanvasSize.iHeight
		* (iHasAlpha ? KAlphaBytesPerPixel : KOpaqueBytesPerPixel);
	if (frameSize * iFrames.Count() > KMaxDecodedAnimationSize)
		{
		TOutputFrame first = {1, 0};
		iFrames.Reset();
		iFrames.AppendL(first);
		}
	}

void CWebpReadCodec::InitFrameHeader(TFrameInfo& aFrameInfo, CFrameImageData& /*aFrameData*/)
	{
	iHeaderInfo = &aFrameInfo;
	iHeaderInfo->SetCurrentFrameState(TFrameInfo::EFrameInfoProcessingFrameHeader);
	}

TFrameState CWebpReadCodec::ProcessFrameHeaderL(TBufPtr8& aData)
	{
	const TOutputFrame& frame = iFrames[CurrentFrame()];
	TFrameInfo& info = *iHeaderInfo;
	info.iFrameCoordsInPixels = TRect(iCanvasSize);
	info.iOverallSizeInPixels = iCanvasSize;
	info.iFrameSizeInPixels = iCanvasSize;
	info.iFrameSizeInTwips.SetSize(iCanvasSize.iWidth * KTwipsPerPixelAt96Dpi,
		iCanvasSize.iHeight * KTwipsPerPixelAt96Dpi);
	info.iBitsPerPixel = iHasAlpha ? 32 : 24;
	info.iDelay = TInt64(frame.iDelayMs) * 1000;
	info.iBackgroundColor = KRgbWhite;
	info.iFlags = TFrameInfo::EColor | TFrameInfo::ECanDither;
	if (iHasAlpha)
		{
		info.iFlags |= TFrameInfo::ETransparencyPossible;
		// Each frame is a whole canvas, so the previous one has to go first. The browser can
		// only clear it to transparent with a 1-bit mask.
		info.iFlags |= iFrames.Count() > 1 ? TFrameInfo::ERestoreToBackground : TFrameInfo::EAlphaChannel;
		info.iFrameDisplayMode = EColor16MA;
		}
	else
		{
		info.iFlags |= TFrameInfo::ELeaveInPlace;
		info.iFrameDisplayMode = EColor16M;
		}
	info.SetCurrentFrameState(TFrameInfo::EFrameInfoProcessingComplete);

	if (CurrentFrame() + 1 == iFrames.Count())
		return EFrameComplete;
	// The framework only asks for another frame if this one used some data.
	aData.Shift(1);
	return EFrameIncomplete;
	}

void CWebpReadCodec::InitFrameL(TFrameInfo& /*aFrameInfo*/, CFrameImageData& /*aFrameImageData*/,
	TBool /*aDisableErrorDiffusion*/, CFbsBitmap& aDestination, CFbsBitmap* aDestinationMask)
	{
	const TSize size = aDestination.SizeInPixels();
	if (size.iWidth < 1 || size.iHeight < 1 || size.iWidth > iCanvasSize.iWidth
		|| size.iHeight > iCanvasSize.iHeight)
		User::Leave(KErrArgument);
	if (iAnimated && size != iCanvasSize)
		User::Leave(KErrNotSupported);
	iDestination = &aDestination;
	iMask = aDestinationMask;

	if (iAnimated && iSourceFrame > iFrames[CurrentFrame()].iSourceEnd)
		{
		// Frames build on each other, so going back means starting over.
		WebPAnimDecoderReset(iAnimDecoder);
		iSourceFrame = 0;
		}
	}

TFrameState CWebpReadCodec::ProcessFrameL(TBufPtr8& /*aSrc*/)
	{
	return DecodeStepL() ? EFrameComplete : EFrameIncomplete;
	}

TBool CWebpReadCodec::DecodeStepL()
	{
	if (iAnimated)
		return ComposeAnimationL();
	DecodeStillL();
	return ETrue;
	}

void CWebpReadCodec::DecodeStillL()
	{
	const TSize size = iDestination->SizeInPixels();
	WebPDecoderConfig config;
	if (!WebPInitDecoderConfig(&config))
		User::Leave(KErrGeneral);
	if (size != iCanvasSize)
		{
		config.options.use_scaling = 1;
		config.options.scaled_width = size.iWidth;
		config.options.scaled_height = size.iHeight;
		}

	const TBool rgb565 = !iHasAlpha && iDestination->DisplayMode() == EColor64K;
	config.output.colorspace = rgb565 ? MODE_RGB_565 : MODE_BGRA;
	config.output.is_external_memory = 1;
	WebPRGBABuffer& buffer = config.output.u.RGBA;
	buffer.stride = size.iWidth * (rgb565 ? 2 : 4);
	buffer.size = buffer.stride * size.iHeight;
	// Not straight into the bitmap: decoding would hold the heap lock for too long.
	buffer.rgba = static_cast<TUint8*>(User::AllocLC(buffer.size));

	const VP8StatusCode status = WebPDecode(iData.bytes, iData.size, &config);
	WebPFreeDecBuffer(&config.output);
	LeaveIfStatusErrorL(status);
	if (rgb565)
		Copy565Rows(buffer.rgba, buffer.stride);
	else
		CopyRowsL(buffer.rgba, buffer.stride);
	CleanupStack::PopAndDestroy(buffer.rgba);
	}

void CWebpReadCodec::Copy565Rows(const TUint8* aPixels, TInt aStride)
	{
	const TSize size = iDestination->SizeInPixels();
	const TInt rowLength = CFbsBitmap::ScanLineLength(size.iWidth, EColor64K);
	iDestination->LockHeap();
	TUint8* row = reinterpret_cast<TUint8*>(iDestination->DataAddress());
	for (TInt y = 0; y < size.iHeight; ++y, row += rowLength, aPixels += aStride)
		Mem::Copy(row, aPixels, aStride);
	if (iMask)
		Mem::Fill(iMask->DataAddress(),
			CFbsBitmap::ScanLineLength(size.iWidth, iMask->DisplayMode()) * size.iHeight, 0xFF);
	iDestination->UnlockHeap();
	}

TBool CWebpReadCodec::ComposeAnimationL()
	{
	const TInt sourceEnd = iFrames[CurrentFrame()].iSourceEnd;
	if (!iAnimDecoder)
		{
		WebPAnimDecoderOptions options;
		if (!WebPAnimDecoderOptionsInit(&options))
			User::Leave(KErrGeneral);
		options.color_mode = MODE_BGRA;
		options.use_threads = 0;
		iAnimDecoder = WebPAnimDecoderNew(&iData, &options);
		User::LeaveIfNull(iAnimDecoder);
		iSourceFrame = 0;
		}
	if (iSourceFrame < sourceEnd)
		{
		TUint8* canvas;
		int timestamp;
		if (!WebPAnimDecoderGetNext(iAnimDecoder, &canvas, &timestamp))
			User::Leave(KErrCorrupt);
		iCanvas = canvas;
		if (++iSourceFrame < sourceEnd)
			return EFalse;
		}
	CopyRowsL(iCanvas, iCanvasSize.iWidth * 4);

	if (CurrentFrame() + 1 == iFrames.Count())
		{
		// Give back the two canvases of the decoder.
		WebPAnimDecoderDelete(iAnimDecoder);
		iAnimDecoder = NULL;
		iSourceFrame = 0;
		}
	return ETrue;
	}

void CWebpReadCodec::CopyRowsL(const TUint8* aPixels, TInt aStride)
	{
	const TSize size = iDestination->SizeInPixels();
	const TDisplayMode mode = iDestination->DisplayMode();
	const TDisplayMode maskMode = iMask ? iMask->DisplayMode() : ENone;
	if (mode != EColor64K && mode != EColor16M && mode != EColor16MU && mode != EColor16MA
		&& mode != EColor4K && mode != EGray256)
		User::Leave(KErrNotSupported);

	// The heap lock covers the heap that all bitmaps share.
	iDestination->LockHeap();
	TUint8* row = reinterpret_cast<TUint8*>(iDestination->DataAddress());
	TUint8* maskRow = iMask ? reinterpret_cast<TUint8*>(iMask->DataAddress()) : NULL;
	const TInt rowLength = CFbsBitmap::ScanLineLength(size.iWidth, mode);
	const TInt maskRowLength = iMask ? CFbsBitmap::ScanLineLength(size.iWidth, maskMode) : 0;
	const TBool blend = iHasAlpha && !iMask && mode != EColor16MA;

	for (TInt y = 0; y < size.iHeight; ++y)
		{
		if (maskRow)
			{
			const TUint8* alpha = aPixels + 3;
			if (maskMode == EGray256)
				{
				for (TInt x = 0; x < size.iWidth; ++x, alpha += 4)
					maskRow[x] = *alpha;
				}
			else
				{
				Mem::FillZ(maskRow, maskRowLength);
				for (TInt x = 0; x < size.iWidth; ++x, alpha += 4)
					{
					if (*alpha & 0x80)
						maskRow[x >> 3] |= TUint8(1 << (x & 7));
					}
				}
			maskRow += maskRowLength;
			}

		const TUint8* src = aPixels;
		if (mode == EColor16MA && !iMask)
			{
			Mem::Copy(row, src, size.iWidth * 4);
			}
		else
			{
			TUint8* dst = row;
			for (TInt x = 0; x < size.iWidth; ++x, src += 4)
				{
				TUint b = src[0];
				TUint g = src[1];
				TUint r = src[2];
				if (blend && src[3] != 255)
					{
					b = Blend(b, 255, src[3]);
					g = Blend(g, 255, src[3]);
					r = Blend(r, 255, src[3]);
					}
				switch (mode)
					{
					case EColor64K:
						*reinterpret_cast<TUint16*>(dst) =
							TUint16(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
						dst += 2;
						break;
					case EColor4K:
						*reinterpret_cast<TUint16*>(dst) =
							TUint16(((r & 0xF0) << 4) | (g & 0xF0) | (b >> 4));
						dst += 2;
						break;
					case EGray256:
						*dst++ = TUint8((r * 2 + g * 5 + b) >> 3);
						break;
					case EColor16M:
						dst[0] = TUint8(b);
						dst[1] = TUint8(g);
						dst[2] = TUint8(r);
						dst += 3;
						break;
					default:	// EColor16MU, and EColor16MA whose alpha is in the mask
						*reinterpret_cast<TUint32*>(dst) = 0xFF000000 | (r << 16) | (g << 8) | b;
						dst += 4;
						break;
					}
				}
			}
		aPixels += aStride;
		row += rowLength;
		}
	iDestination->UnlockHeap();
	}

// ---------------------------------------------------------------------------

CWebpDecoder* CWebpDecoder::NewL()
	{
	return new (ELeave) CWebpDecoder;
	}

void CWebpDecoder::ImageType(TInt /*aFrameNumber*/, TUid& aImageType, TUid& aImageSubType) const
	{
	aImageType = TUid::Uid(KImageTypeWebpUidValue);
	aImageSubType = KNullUid;
	}

void CWebpDecoder::ScanDataL()
	{
	TPtrC8 data;
	ReadDataL(0, data, KRiffHeaderSize);
	if (data.Length() < KRiffHeaderSize)
		User::Leave(KErrUnderflow);
	if (data.Left(4) != _L8("RIFF") || data.Mid(8, 4) != _L8("WEBP"))
		User::Leave(KErrCorrupt);
	const TUint riffSize = data[4] | (data[5] << 8) | (data[6] << 16) | (TUint(data[7]) << 24);
	if (riffSize < TUint(KRiffHeaderSize) || riffSize > TUint(KMaxTInt / 2))
		User::Leave(KErrCorrupt);
	const TInt size = riffSize + 8;

	// Check for the last byte before trusting the size with an allocation.
	ReadDataL(size - 1, data, 1);
	if (data.Length() < 1)
		User::Leave(KErrUnderflow);
	HBufC8* file = HBufC8::NewLC(size);
	TPtr8 des(file->Des());
	while (des.Length() < size)
		{
		ReadDataL(des.Length(), data, Min(KReadChunkSize, size - des.Length()));
		if (data.Length() == 0)
			User::Leave(KErrUnderflow);
		des.Append(data);
		}
	CleanupStack::Pop(file);
	CWebpReadCodec* codec = CWebpReadCodec::NewL(file);
	SetImageReadCodec(codec);

	TFrameInfo info(ImageInfo());
	info.iOverallSizeInPixels = codec->CanvasSize();
	SetImageInfo(info);
	SetStartPosition(0);
	SetPosition(0);
	SetDataLength(size);
	ReadFrameHeadersL();
	}

TInt CWebpDecoder::FrameHeaderBlockSize(TInt /*aFrameNumber*/) const
	{
	return 16;
	}

void CWebpDecoder::DoConvert()
	{
	TBool complete = EFalse;
	TRAPD(err, complete = static_cast<CWebpReadCodec*>(ImageReadCodec())->DecodeStepL());
	if (err != KErrNone || complete)
		HandleProcessFrameResult(err, EFrameComplete);
	else
		SelfComplete(KErrNone);
	}

CFrameInfoStrings* CWebpDecoder::FrameInfoStringsL(RFs& /*aFs*/, TInt aFrameNumber)
	{
	const TFrameInfo& info = FrameInfo(aFrameNumber);
	CFrameInfoStrings* strings = CFrameInfoStrings::NewLC();
	strings->SetDecoderL(_L("Decoder: WebP decoder V1.0"));
	strings->SetFormatL(_L("Format: WebP"));
	TBuf<64> text;
	text.Format(_L("Dimensions: %dx%d pixels"), info.iOverallSizeInPixels.iWidth,
		info.iOverallSizeInPixels.iHeight);
	strings->SetDimensionsL(text);
	text.Format(_L("Depth: %dbpp colour"), info.iBitsPerPixel);
	strings->SetDepthL(text);
	if (info.iFlags & TFrameInfo::EAlphaChannel)
		strings->SetDetailsL(_L("Details: Image includes alpha channel"));
	CleanupStack::Pop(strings);
	return strings;
	}
