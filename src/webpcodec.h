#ifndef WEBPCODEC_H
#define WEBPCODEC_H

#include <icl/imageplugin.h>
#include <icl/imagecodec.h>
#include "webp/decode.h"
#include "webp/demux.h"

class CWebpReadCodec : public CImageReadCodec
	{
public:
	/** Takes ownership of aFile, which holds the whole file. */
	static CWebpReadCodec* NewL(HBufC8* aFile);
	~CWebpReadCodec();

	const TSize& CanvasSize() const { return iCanvasSize; }

	/** Decodes the next part of the current frame. Returns ETrue once the frame is in the bitmaps. */
	TBool DecodeStepL();

	// from CImageReadCodec
	void InitFrameHeader(TFrameInfo& aFrameInfo, CFrameImageData& aFrameData);
	TFrameState ProcessFrameHeaderL(TBufPtr8& aData);
	void InitFrameL(TFrameInfo& aFrameInfo, CFrameImageData& aFrameImageData, TBool aDisableErrorDiffusion,
		CFbsBitmap& aDestination, CFbsBitmap* aDestinationMask);
	TFrameState ProcessFrameL(TBufPtr8& aSrc);

private:
	/** A frame as the client sees it, which can stand for several short frames of the file. */
	struct TOutputFrame
		{
		TInt iSourceEnd;	// number of file frames composed once this one is complete
		TInt iDelayMs;
		};

	CWebpReadCodec();
	void ConstructL(HBufC8* aFile);
	void ScanAnimationL();
	void DecodeStillL();
	TBool ComposeAnimationL();
	void Copy565Rows(const TUint8* aPixels, TInt aStride);
	/** Copies BGRA rows into the bitmaps. */
	void CopyRowsL(const TUint8* aPixels, TInt aStride);

private:
	HBufC8* iFile;
	WebPData iData;
	TSize iCanvasSize;
	TBool iAnimated;
	TBool iHasAlpha;
	RArray<TOutputFrame> iFrames;

	WebPAnimDecoder* iAnimDecoder;
	const TUint8* iCanvas;		// owned by iAnimDecoder
	TInt iSourceFrame;			// number of file frames composed so far

	TFrameInfo* iHeaderInfo;	// not owned
	CFbsBitmap* iDestination;	// not owned
	CFbsBitmap* iMask;			// not owned
	};

class CWebpDecoder : public CImageDecoderPlugin
	{
public:
	static CWebpDecoder* NewL();

	// from CImageDecoderPlugin
	void ImageType(TInt aFrameNumber, TUid& aImageType, TUid& aImageSubType) const;
	CFrameInfoStrings* FrameInfoStringsL(RFs& aFs, TInt aFrameNumber);

protected:
	void ScanDataL();
	TInt FrameHeaderBlockSize(TInt aFrameNumber) const;
	void DoConvert();
	};

#endif
