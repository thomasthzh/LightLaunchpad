#pragma once
#include <d3d11.h>

namespace llp::material
{
// Final pass on the worker's immediate context. Input is premultiplied BGRA.
// Draw replaces pipeline state and unbinds the input before returning.
class InkCompositor final
{
public:
    InkCompositor() = default;
    ~InkCompositor() { Reset(); }
    InkCompositor(const InkCompositor&) = delete;
    InkCompositor& operator=(const InkCompositor&) = delete;
    HRESULT Initialize(ID3D11Device* device) noexcept;
    HRESULT Draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
        ID3D11ShaderResourceView* ink, UINT width, UINT height, float opacity) noexcept;
    void Reset() noexcept;
private:
    ID3D11VertexShader* vertex_ = nullptr;
    ID3D11PixelShader* pixel_ = nullptr;
    ID3D11InputLayout* layout_ = nullptr;
    ID3D11Buffer* vertices_ = nullptr;
    ID3D11Buffer* indices_ = nullptr;
    ID3D11Buffer* projection_ = nullptr;
    ID3D11BlendState* blend_ = nullptr;
    ID3D11RasterizerState* raster_ = nullptr;
    ID3D11DepthStencilState* depth_ = nullptr;
    ID3D11SamplerState* sampler_ = nullptr;
    float opacity_ = 1.f;
};
}
