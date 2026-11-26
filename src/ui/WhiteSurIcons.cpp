#include "pch.h"

#include "ui/WhiteSurIconData.h"
#include "ui/WhiteSurIcons.h"

namespace {

// 将内存 PNG 字节包装成 IStream 供 WIC 解码。
class MemoryStream : public IStream {
public:
    explicit MemoryStream(const unsigned char* data, ULONG size) : m_data(data), m_size(size) {}

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (riid == IID_IUnknown || riid == IID_IStream || riid == IID_ISequentialStream) {
            *ppv = static_cast<IStream*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_ref); }
    STDMETHODIMP_(ULONG) Release() override {
        const ULONG r = InterlockedDecrement(&m_ref);
        if (r == 0) delete this;
        return r;
    }

    // ISequentialStream
    STDMETHODIMP Read(void* pv, ULONG cb, ULONG* pcbRead) override {
        if (!pv) return E_POINTER;
        const ULONG remaining = m_size > m_pos ? (m_size - m_pos) : 0;
        const ULONG n = (std::min)(cb, remaining);
        if (n) memcpy(pv, m_data + m_pos, n);
        m_pos += n;
        if (pcbRead) *pcbRead = n;
        return S_OK;
    }
    STDMETHODIMP Write(const void*, ULONG, ULONG* pcbWritten) override {
        if (pcbWritten) *pcbWritten = 0;
        return E_NOTIMPL;
    }

    // IStream
    STDMETHODIMP Seek(LARGE_INTEGER dlibMove, DWORD dwOrigin, ULARGE_INTEGER* plibNewPosition) override {
        LONGLONG base = 0;
        if (dwOrigin == STREAM_SEEK_SET) base = 0;
        else if (dwOrigin == STREAM_SEEK_CUR) base = m_pos;
        else if (dwOrigin == STREAM_SEEK_END) base = m_size;
        else return STG_E_INVALIDFUNCTION;
        const LONGLONG np = base + dlibMove.QuadPart;
        if (np < 0) return STG_E_INVALIDFUNCTION;
        m_pos = static_cast<ULONG>((std::min)(np, static_cast<LONGLONG>(m_size)));
        if (plibNewPosition) plibNewPosition->QuadPart = m_pos;
        return S_OK;
    }
    STDMETHODIMP SetSize(ULARGE_INTEGER) override { return E_NOTIMPL; }
    STDMETHODIMP CopyTo(IStream*, ULARGE_INTEGER, ULARGE_INTEGER*, ULARGE_INTEGER*) override {
        return E_NOTIMPL;
    }
    STDMETHODIMP Commit(DWORD) override { return S_OK; }
    STDMETHODIMP Revert() override { return S_OK; }
    STDMETHODIMP LockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return E_NOTIMPL; }
    STDMETHODIMP UnlockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return E_NOTIMPL; }
    STDMETHODIMP Stat(STATSTG* pstatstg, DWORD) override {
        if (!pstatstg) return E_POINTER;
        memset(pstatstg, 0, sizeof(*pstatstg));
        pstatstg->type = STGTY_STREAM;
        pstatstg->cbSize.QuadPart = m_size;
        return S_OK;
    }
    STDMETHODIMP Clone(IStream** ppstm) override {
        if (!ppstm) return E_POINTER;
        *ppstm = new MemoryStream(m_data, m_size);
        return S_OK;
    }

private:
    LONG m_ref = 1;
    const unsigned char* m_data = nullptr;
    ULONG m_size = 0;
    ULONG m_pos = 0;
};

// 简易 base64 解码。
std::vector<unsigned char> DecodeBase64(const std::string& in) {
    static const char tbl[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    auto val = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };
    std::vector<unsigned char> out;
    out.reserve(in.size() * 3 / 4);
    int acc = 0, bits = 0;
    for (char c : in) {
        if (c == '=') break;
        const int v = val(c);
        if (v < 0) continue;
        acc = (acc << 6) | v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<unsigned char>((acc >> bits) & 0xFF));
        }
    }
    return out;
}
IconBitmap DecodePngMemory(const unsigned char* data, unsigned int size) {
    winrt::com_ptr<IWICImagingFactory> wic;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(wic.put()))) ||
        !wic) {
        return {};
    }

    winrt::com_ptr<IStream> stream;
    stream.attach(static_cast<IStream*>(new MemoryStream(data, size)));
    winrt::com_ptr<IWICBitmapDecoder> decoder;
    if (FAILED(wic->CreateDecoderFromStream(stream.get(), nullptr, WICDecodeMetadataCacheOnDemand,
                                            decoder.put())) ||
        !decoder) {
        return {};
    }
    winrt::com_ptr<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder->GetFrame(0, frame.put())) || !frame) return {};

    UINT w = 0, h = 0;
    if (FAILED(frame->GetSize(&w, &h)) || w == 0 || h == 0) return {};

    winrt::com_ptr<IWICFormatConverter> converter;
    if (FAILED(wic->CreateFormatConverter(converter.put())) || !converter) return {};
    if (FAILED(converter->Initialize(frame.get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
                                     nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
        return {};
    }

    IconBitmap bmp;
    bmp.width = static_cast<int>(w);
    bmp.height = static_cast<int>(h);
    bmp.bgra.resize(static_cast<size_t>(w) * h * 4);
    if (FAILED(converter->CopyPixels(nullptr, w * 4, static_cast<UINT>(bmp.bgra.size()), bmp.bgra.data()))) {
        return {};
    }
    return bmp;
}

// 最近邻/双线性缩放到目标尺寸（保持正方形，预乘 BGRA）。
IconBitmap ScaleBitmap(const IconBitmap& src, int sizePx) {
    if (src.Empty() || sizePx <= 0) return {};
    if (src.width == sizePx && src.height == sizePx) return src;
    IconBitmap out;
    out.width = sizePx;
    out.height = sizePx;
    out.bgra.resize(static_cast<size_t>(sizePx) * sizePx * 4, 0);
    const float sx = static_cast<float>(src.width) / sizePx;
    const float sy = static_cast<float>(src.height) / sizePx;
    for (int y = 0; y < sizePx; ++y) {
        const int sy0 = (std::min)(src.height - 1, static_cast<int>(y * sy));
        for (int x = 0; x < sizePx; ++x) {
            const int sx0 = (std::min)(src.width - 1, static_cast<int>(x * sx));
            const size_t s = (static_cast<size_t>(sy0) * src.width + sx0) * 4;
            const size_t d = (static_cast<size_t>(y) * sizePx + x) * 4;
            out.bgra[d + 0] = src.bgra[s + 0];
            out.bgra[d + 1] = src.bgra[s + 1];
            out.bgra[d + 2] = src.bgra[s + 2];
            out.bgra[d + 3] = src.bgra[s + 3];
        }
    }
    return out;
}

std::wstring NormalizeExeKey(std::wstring s) {
    // 去路径、去 .exe、转小写
    const size_t slash = s.find_last_of(L"\\/");
    if (slash != std::wstring::npos) s = s.substr(slash + 1);
    for (wchar_t& c : s) c = towlower(c);
    if (s.size() > 4 && s.substr(s.size() - 4) == L".exe") s = s.substr(0, s.size() - 4);
    return s;
}

}  // namespace

IconBitmap WhiteSurIcons::TryGet(const std::wstring& exeFileName, int desiredSizePx) {
    const std::wstring key = NormalizeExeKey(exeFileName);
    if (key.empty()) return {};
    const auto& all = WhiteSurIconData::AllBase64();
    auto it = all.find(key);
    if (it == all.end()) return {};
    const std::vector<unsigned char> bytes = DecodeBase64(it->second);
    if (bytes.empty()) return {};
    const IconBitmap decoded = DecodePngMemory(bytes.data(), static_cast<unsigned int>(bytes.size()));
    if (decoded.Empty()) return {};
    return ScaleBitmap(decoded, desiredSizePx);
}

bool WhiteSurIcons::IsAvailable() {
    return !WhiteSurIconData::AllBase64().empty();
}
