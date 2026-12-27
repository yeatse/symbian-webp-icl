// Compares the ARMv6 functions of libwebp with the C ones, bit by bit, and times both.
// The report goes to C:\webptest.txt. Files in C:\webptest\ are decoded as well.
#include <e32base.h>
#include <hal.h>
#include <f32file.h>
#include "src/dsp/dsp.h"
#include "src/dsp/lossless.h"
#include "webp/decode.h"

extern "C" {
extern VP8CPUInfo VP8GetCPUInfo;
extern WebPUpsampleLinePairFunc WebPUpsamplers[];
}

static int PlainC(CPUFeature) { return 0; }

static TUint32 gSeed = 1;
static TUint Rand()
	{
	gSeed = gSeed * 1664525 + 1013904223;
	return gSeed >> 8;
	}

static RFile gReport;
static TInt gFailures;

static void Print(TRefByValue<const TDesC8> aFormat, ...)
	{
	VA_LIST list;
	VA_START(list, aFormat);
	TBuf8<256> line;
	line.AppendFormatList(aFormat, list);
	line.Append('\n');
	gReport.Write(line);
	gReport.Flush();
	}

const TInt KStride = 64;
const TInt KSize = KStride * 40;

/** One buffer set per implementation, filled alike. */
struct TBuffers
	{
	uint32_t iDst[KSize / 4];
	uint32_t iIn[KSize / 4];
	uint32_t iOut[KSize / 4];
	};

struct TTable
	{
	VP8DecIdct2 iTransform;
	VP8DecIdct iTransformDc, iTransformAc3;
	VP8LumaFilterFunc iLuma[4];
	VP8ChromaFilterFunc iChroma[4];
	VP8SimpleFilterFunc iSimple[4];
	VP8PredFunc iPred4[10], iPred16[7], iPred8[7];
	WebPUpsampleLinePairFunc iUp565, iUpBgra;
	VP8LPredictorAddSubFunc iPredictor[14];
	VP8LProcessDecBlueAndRedFunc iAddGreen;
	VP8LTransformColorInverseFunc iColor;
	VP8LConvertFunc iTo565;
	};

static void Load(TTable& t, VP8CPUInfo aInfo)
	{
	VP8GetCPUInfo = aInfo;
	VP8DspInit();
	VP8LDspInit();
	WebPInitUpsamplers();
	t.iTransform = VP8Transform; t.iTransformDc = VP8TransformDC; t.iTransformAc3 = VP8TransformAC3;
	t.iLuma[0] = VP8VFilter16; t.iLuma[1] = VP8HFilter16;
	t.iLuma[2] = VP8VFilter16i; t.iLuma[3] = VP8HFilter16i;
	t.iChroma[0] = VP8VFilter8; t.iChroma[1] = VP8HFilter8;
	t.iChroma[2] = VP8VFilter8i; t.iChroma[3] = VP8HFilter8i;
	t.iSimple[0] = VP8SimpleVFilter16; t.iSimple[1] = VP8SimpleHFilter16;
	t.iSimple[2] = VP8SimpleVFilter16i; t.iSimple[3] = VP8SimpleHFilter16i;
	TInt i;
	for (i = 0; i < 10; ++i) t.iPred4[i] = VP8PredLuma4[i];
	for (i = 0; i < 7; ++i) { t.iPred16[i] = VP8PredLuma16[i]; t.iPred8[i] = VP8PredChroma8[i]; }
	t.iUp565 = WebPUpsamplers[MODE_RGB_565]; t.iUpBgra = WebPUpsamplers[MODE_BGRA];
	for (i = 0; i < 14; ++i) t.iPredictor[i] = VP8LPredictorsAdd[i];
	t.iAddGreen = VP8LAddGreenToBlueAndRed; t.iColor = VP8LTransformColorInverse;
	t.iTo565 = VP8LConvertBGRAToRGB565;
	}

enum TKind { ETransform, ETransformDc, ETransformAc3, ELuma, EChroma, ESimple, EPred4, EPred16, EPred8,
	EUp565, EUpBgra, EPredictor, EAddGreen, EColor, ETo565 };

struct TParams { TInt iA, iB, iC, iLen; };

static void Run(const TTable& t, TKind k, TInt n, TBuffers& b, const TParams& p)
	{
	TUint8* dst = reinterpret_cast<TUint8*>(b.iDst);
	const TInt16* coeffs = reinterpret_cast<const TInt16*>(b.iIn);
	const TUint8* in = reinterpret_cast<const TUint8*>(b.iIn);
	TUint8* out = reinterpret_cast<TUint8*>(b.iOut);
	TUint8* block = dst + 4 * BPS + 8;		// predictions and transforms
	TUint8* edge = dst + 8 * KStride + 8;	// filters
	switch (k)
		{
		case ETransform: t.iTransform(coeffs, block, p.iA & 1); break;
		case ETransformDc: t.iTransformDc(coeffs, block); break;
		case ETransformAc3: t.iTransformAc3(coeffs, block); break;
		case ELuma: t.iLuma[n](edge, KStride, p.iA, p.iB, p.iC); break;
		case EChroma: t.iChroma[n](edge, edge + 24, KStride, p.iA, p.iB, p.iC); break;
		case ESimple: t.iSimple[n](edge, KStride, p.iA); break;
		case EPred4: t.iPred4[n](block); break;
		case EPred16: t.iPred16[n](block); break;
		case EPred8: t.iPred8[n](block); break;
		case EUp565: case EUpBgra:
			(k == EUp565 ? t.iUp565 : t.iUpBgra)(in, n ? in + 256 : NULL, in + 512, in + 768, in + 1024,
				in + 1280, out, out + 1280, p.iLen);
			break;
		case EPredictor: t.iPredictor[n](b.iIn, b.iDst + 1, p.iLen, b.iOut + 1); break;
		case EAddGreen: t.iAddGreen(b.iIn, p.iLen, b.iOut); break;
		case EColor:
			{
			VP8LMultipliers m = { TUint8(p.iA), TUint8(p.iB), TUint8(p.iC) };
			t.iColor(&m, b.iIn, p.iLen, b.iOut);
			break;
			}
		case ETo565: t.iTo565(b.iIn, p.iLen, out); break;
		}
	}

static void Prepare(TKind k, TBuffers& b, TParams& p, TInt aRound)
	{
	TUint8* dst = reinterpret_cast<TUint8*>(b.iDst);
	TInt i;
	// Smooth content makes the filters work, noise reaches the clipping.
	const TInt spread = 1 << (1 + aRound % 8);
	const TInt base = Rand() & 255;
	for (i = 0; i < KSize; ++i)
		{
		const TInt v = base + TInt(Rand() % spread) - spread / 2;
		dst[i] = TUint8(Max(0, Min(255, v)));
		}
	for (i = 0; i < KSize / 4; ++i)
		{
		b.iIn[i] = Rand() ^ (Rand() << 16);
		b.iOut[i] = 0x12345678 * i;
		}
	p.iA = Rand(); p.iB = Rand(); p.iC = Rand();
	p.iLen = 1 + Rand() % 160;
	if (k <= ETransformAc3)
		{
		TInt16* coeffs = reinterpret_cast<TInt16*>(b.iIn);
		const TInt range = 2 << (aRound % 11);
		for (i = 0; i < 32; ++i)
			coeffs[i] = TInt16(TInt(Rand() % (2 * range)) - range);
		}
	else if (k == ELuma || k == EChroma || k == ESimple)
		{
		p.iA = 1 + p.iA % 193; p.iB = 1 + p.iB % 63; p.iC = p.iC % 4;
		}
	}

struct TCase { const char* iName; TKind iKind; TInt iCount; };
static const TCase KCases[] =
	{
	{"idct", ETransform, 1}, {"idct dc", ETransformDc, 1}, {"idct ac3", ETransformAc3, 1},
	{"luma filter", ELuma, 4}, {"chroma filter", EChroma, 4}, {"simple filter", ESimple, 4},
	{"pred 4x4", EPred4, 10}, {"pred 16x16", EPred16, 7}, {"pred 8x8", EPred8, 7},
	{"upsample 565", EUp565, 2}, {"upsample bgra", EUpBgra, 2}, {"predictor", EPredictor, 14},
	{"add green", EAddGreen, 1}, {"color transform", EColor, 1}, {"to 565", ETo565, 1}
	};

static TInt Time(const TTable& t, TKind k, TInt n, TBuffers& b, const TParams& p, TInt aLoops)
	{
	const TUint32 start = User::FastCounter();
	for (TInt i = 0; i < aLoops; ++i)
		Run(t, k, n, b, p);
	return TInt(User::FastCounter() - start);
	}

static void DecodeFilesL(RFs& aFs, TInt aFrequency)
	{
	CDir* dir;
	if (aFs.GetDir(_L("C:\\webptest\\*.webp"), KEntryAttNormal, ESortByName, dir) != KErrNone)
		return;
	CleanupStack::PushL(dir);
	for (TInt i = 0; i < dir->Count(); ++i)
		{
		TFileName name(_L("C:\\webptest\\"));
		name.Append((*dir)[i].iName);
		RFile file;
		User::LeaveIfError(file.Open(aFs, name, EFileRead));
		HBufC8* data = HBufC8::NewLC((*dir)[i].iSize);
		TPtr8 des(data->Des());
		file.Read(des);
		file.Close();
		int w, h;
		if (!WebPGetInfo(des.Ptr(), des.Length(), &w, &h))
			{
			Print(_L8("%d: no info"), i);
			CleanupStack::PopAndDestroy(data);
			continue;
			}
		const TInt size = w * h * 4;
		TUint8* pixels[2];
		pixels[0] = static_cast<TUint8*>(User::AllocZL(size));
		pixels[1] = static_cast<TUint8*>(User::AllocZL(size));
		for (TInt mode = 0; mode < 2; ++mode)
			{
			TInt ms[2];
			for (TInt simd = 0; simd < 2; ++simd)
				{
				VP8GetCPUInfo = simd ? NULL : PlainC;
				ms[simd] = KMaxTInt;
				for (TInt pass = 0; pass < 3; ++pass)
					{
					WebPDecoderConfig config;
					WebPInitDecoderConfig(&config);
					config.output.colorspace = mode ? MODE_BGRA : MODE_RGB_565;
					config.output.is_external_memory = 1;
					config.output.u.RGBA.rgba = pixels[simd];
					config.output.u.RGBA.stride = w * (mode ? 4 : 2);
					config.output.u.RGBA.size = size;
					const TUint32 start = User::FastCounter();
					const VP8StatusCode status = WebPDecode(des.Ptr(), des.Length(), &config);
					const TInt elapsed = TInt(TInt64(User::FastCounter() - start) * 100000 / aFrequency);
					if (status != VP8_STATUS_OK) Print(_L8("status %d"), status);
					ms[simd] = Min(ms[simd], elapsed);
					}
				}
			const TBool same = Mem::Compare(pixels[0], size, pixels[1], size) == 0;
			if (!same) ++gFailures;
			TBuf8<64> name8;
			name8.Copy((*dir)[i].iName);
			Print(_L8("%S %dx%d %s: C %d.%02d ms, ARMv6 %d.%02d ms, %s"), &name8, w, h, mode ? "bgra" : "565",
				ms[0] / 100, ms[0] % 100, ms[1] / 100, ms[1] % 100, same ? "same" : "DIFFERENT");
			}
		User::Free(pixels[0]);
		User::Free(pixels[1]);
		CleanupStack::PopAndDestroy(data);
		}
	CleanupStack::PopAndDestroy(dir);
	}

static TInt DecodeTime(const TDesC8& aData, TUint8* aPixels, TInt aWidth, TInt aSize)
	{
	TInt best = KMaxTInt;
	for (TInt pass = 0; pass < 6; ++pass)
		{
		WebPDecoderConfig config;
		WebPInitDecoderConfig(&config);
		config.output.colorspace = MODE_RGB_565;
		config.output.is_external_memory = 1;
		config.output.u.RGBA.rgba = aPixels;
		config.output.u.RGBA.stride = aWidth * 2;
		config.output.u.RGBA.size = aSize;
		const TUint32 start = User::FastCounter();
		WebPDecode(aData.Ptr(), aData.Length(), &config);
		best = Min(best, TInt(User::FastCounter() - start));
		}
	return best;
	}

template <typename T> static TInt Without(T& aSlot, T aPlain, const TDesC8& aData, TUint8* aPixels, TInt aWidth, TInt aSize)
	{
	const T simd = aSlot;
	aSlot = aPlain;
	const TInt time = DecodeTime(aData, aPixels, aWidth, aSize);
	aSlot = simd;
	return time;
	}

/** Decodes a file with one ARMv6 function at a time replaced by the C one. */
static void AblateL(RFs& aFs, const TTable& c, const TDesC& aName)
	{
	RFile file;
	if (file.Open(aFs, aName, EFileRead) != KErrNone)
		return;
	TInt length = 0;
	file.Size(length);
	HBufC8* data = HBufC8::NewLC(length);
	TPtr8 des(data->Des());
	file.Read(des);
	file.Close();
	int w = 0, h = 0;
	WebPGetInfo(des.Ptr(), des.Length(), &w, &h);
	const TInt size = w * h * 2;
	TUint8* pixels = static_cast<TUint8*>(User::AllocLC(size));
	VP8GetCPUInfo = PlainC;
	const TInt plain = DecodeTime(des, pixels, w, size);
	VP8GetCPUInfo = NULL;
	const TInt all = DecodeTime(des, pixels, w, size);
	TBuf8<64> name8;
	name8.Copy(aName.Right(16));
	Print(_L8("%S: C is %d, a C function costs in 1/1000 of the ARMv6 time:"), &name8, TInt(TInt64(plain) * 1000 / all));
#define WITHOUT(SLOT, PLAIN) \
	{ const TInt t = Without(SLOT, PLAIN, des, pixels, w, size); Print(_L8("  " #SLOT " %d"), TInt(TInt64(t) * 1000 / all) - 1000); }
	WITHOUT(VP8Transform, c.iTransform)
	WITHOUT(VP8TransformDC, c.iTransformDc)
	WITHOUT(VP8TransformAC3, c.iTransformAc3)
	WITHOUT(VP8VFilter16, c.iLuma[0])
	WITHOUT(VP8HFilter16, c.iLuma[1])
	WITHOUT(VP8VFilter16i, c.iLuma[2])
	WITHOUT(VP8HFilter16i, c.iLuma[3])
	WITHOUT(VP8VFilter8, c.iChroma[0])
	WITHOUT(VP8HFilter8, c.iChroma[1])
	WITHOUT(VP8VFilter8i, c.iChroma[2])
	WITHOUT(VP8HFilter8i, c.iChroma[3])
	WITHOUT(VP8SimpleVFilter16, c.iSimple[0])
	WITHOUT(VP8SimpleHFilter16, c.iSimple[1])
	WITHOUT(VP8SimpleVFilter16i, c.iSimple[2])
	WITHOUT(VP8SimpleHFilter16i, c.iSimple[3])
	WITHOUT(WebPUpsamplers[MODE_RGB_565], c.iUp565)
	WITHOUT(VP8LAddGreenToBlueAndRed, c.iAddGreen)
	WITHOUT(VP8LTransformColorInverse, c.iColor)
	WITHOUT(VP8LConvertBGRAToRGB565, c.iTo565)
	for (TInt i = 0; i < 14; ++i)
		{
		const TInt t = Without(VP8LPredictorsAdd[i], c.iPredictor[i], des, pixels, w, size);
		Print(_L8("  predictor %d: %d"), i, TInt(TInt64(t) * 1000 / all) - 1000);
		}
	CleanupStack::PopAndDestroy(2, data);
	}

static void MainL()
	{
	RFs fs;
	User::LeaveIfError(fs.Connect());
	CleanupClosePushL(fs);
	User::LeaveIfError(gReport.Replace(fs, _L("C:\\webptest.txt"), EFileWrite | EFileShareAny));
	TInt frequency = 0;
	HAL::Get(HAL::EFastCounterFrequency, frequency);

	TTable* tables = new (ELeave) TTable[2];
	Load(tables[0], PlainC);
	Load(tables[1], NULL);
	TEntry entry;
	if (fs.Entry(_L("C:\\webptest\\ablate"), entry) == KErrNone)
		{
		AblateL(fs, tables[0], _L("C:\\webptest\\m80.webp"));
		AblateL(fs, tables[0], _L("C:\\webptest\\msimple.webp"));
		AblateL(fs, tables[0], _L("C:\\webptest\\mll.webp"));
		Print(_L8("done, %d failures"), gFailures);
		gReport.Close();
		CleanupStack::PopAndDestroy(&fs);
		return;
		}
	TBuffers* buffers = new (ELeave) TBuffers[2];
	for (TUint c = 0; c < sizeof(KCases) / sizeof(KCases[0]); ++c)
		{
		const TCase& test = KCases[c];
		for (TInt n = 0; n < test.iCount; ++n)
			{
			TParams params;
			TInt bad = 0;
			for (TInt round = 0; round < 3000; ++round)
				{
				Prepare(test.iKind, buffers[0], params, round);
				Mem::Copy(&buffers[1], &buffers[0], sizeof(TBuffers));
				Run(tables[0], test.iKind, n, buffers[0], params);
				Run(tables[1], test.iKind, n, buffers[1], params);
				if (Mem::Compare(reinterpret_cast<TUint8*>(&buffers[0]), sizeof(TBuffers),
						reinterpret_cast<TUint8*>(&buffers[1]), sizeof(TBuffers)) != 0)
					++bad;
				}
			if (bad) ++gFailures;
			params.iLen = 160;
			const TInt loops = 4000;
			TInt time[2];
			for (TInt i = 0; i < 2; ++i)
				time[i] = Min(Time(tables[i], test.iKind, n, buffers[0], params, loops),
					Time(tables[i], test.iKind, n, buffers[0], params, loops));
			Print(_L8("%s %d: %d bad, C/ARMv6 time %d%%"), test.iName, n, bad,
				time[1] > 0 ? TInt(TInt64(time[0]) * 100 / time[1]) : 0);
			}
		}
	DecodeFilesL(fs, frequency);
	Print(_L8("done, %d failures"), gFailures);
	gReport.Close();
	CleanupStack::PopAndDestroy(&fs);
	}

TInt E32Main()
	{

	CTrapCleanup* cleanup = CTrapCleanup::New();
	TRAPD(err, MainL());
	delete cleanup;
	return err;
	}
