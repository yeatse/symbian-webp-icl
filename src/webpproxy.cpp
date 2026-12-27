#include <ecom/ecom.h>
#include <ecom/implementationproxy.h>
#include <icl/imageconstruct.h>
#include "webpcodec.h"
#include "webpuids.hrh"

class CWebpDecodeConstruct : public CImageDecodeConstruct
	{
public:
	static CWebpDecodeConstruct* NewL()
		{
		CWebpDecodeConstruct* self = new (ELeave) CWebpDecodeConstruct;
		CleanupStack::PushL(self);
		self->ConstructL();
		CleanupStack::Pop(self);
		return self;
		}

	CImageDecoderPlugin* NewPluginL() const
		{
		return CWebpDecoder::NewL();
		}
	};

const TImplementationProxy KImplementationTable[] =
	{
	IMPLEMENTATION_PROXY_ENTRY(KWebpDecoderImplementationUidValue, CWebpDecodeConstruct::NewL)
	};

EXPORT_C const TImplementationProxy* ImplementationGroupProxy(TInt& aTableCount)
	{
	aTableCount = sizeof(KImplementationTable) / sizeof(TImplementationProxy);
	return KImplementationTable;
	}
