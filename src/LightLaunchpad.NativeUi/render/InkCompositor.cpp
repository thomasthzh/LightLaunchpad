#include "InkCompositor.h"
#include <d3dcompiler.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace llp::material
{
namespace
{
// Shader pair from Dear ImGui v1.92.2's MIT-licensed DX11 backend.
// https://github.com/ocornut/imgui/blob/v1.92.2/backends/imgui_impl_dx11.cpp
// Float vertex color preserves the existing DrawBitmap opacity. The blend
// state uses ONE because the existing DirectWrite ink is premultiplied.
constexpr char VertexShader[] = R"(
cbuffer vertexBuffer : register(b0) { float4x4 ProjectionMatrix; };
struct VS_INPUT { float2 pos : POSITION; float4 col : COLOR0; float2 uv : TEXCOORD0; };
struct PS_INPUT { float4 pos : SV_POSITION; float4 col : COLOR0; float2 uv : TEXCOORD0; };
PS_INPUT main(VS_INPUT input) {
    PS_INPUT output;
    output.pos = mul(ProjectionMatrix, float4(input.pos.xy, 0.f, 1.f));
    output.col = input.col; output.uv = input.uv; return output;
})";
constexpr char PixelShader[] = R"(
struct PS_INPUT { float4 pos : SV_POSITION; float4 col : COLOR0; float2 uv : TEXCOORD0; };
sampler sampler0; Texture2D texture0;
float4 main(PS_INPUT input) : SV_Target {
    float4 out_col = input.col * texture0.Sample(sampler0, input.uv);
    return out_col;
})";
struct Vertex { float x, y, u, v, color[4]; };
void FillVertices(Vertex (&v)[4], float opacity)
{
    v[0] = {-1, 1, 0, 0, {opacity,opacity,opacity,opacity}};
    v[1] = { 1, 1, 1, 0, {opacity,opacity,opacity,opacity}};
    v[2] = { 1,-1, 1, 1, {opacity,opacity,opacity,opacity}};
    v[3] = {-1,-1, 0, 1, {opacity,opacity,opacity,opacity}};
}
template<class T> void Release(T*& value) { if(value){value->Release();value=nullptr;} }
struct Blob { ID3DBlob* value=nullptr; ~Blob(){Release(value);} };
HRESULT Compile(const char* source, const char* target, ID3DBlob** output)
{
    Blob errors;
    return D3DCompile(source,std::strlen(source),"LLP.ImGui.Ink",nullptr,nullptr,
        "main",target,0,0,output,&errors.value);
}
}

HRESULT InkCompositor::Initialize(ID3D11Device* device) noexcept
{
    Reset(); if(!device)return E_INVALIDARG;
    const auto fail=[this](HRESULT result){Reset();return result;};
    Blob vs,ps; HRESULT hr=Compile(VertexShader,"vs_4_0",&vs.value);
    if(FAILED(hr))return fail(hr);
    hr=Compile(PixelShader,"ps_4_0",&ps.value);if(FAILED(hr))return fail(hr);
    hr=device->CreateVertexShader(vs.value->GetBufferPointer(),vs.value->GetBufferSize(),nullptr,&vertex_);if(FAILED(hr))return fail(hr);
    hr=device->CreatePixelShader(ps.value->GetBufferPointer(),ps.value->GetBufferSize(),nullptr,&pixel_);if(FAILED(hr))return fail(hr);
    const D3D11_INPUT_ELEMENT_DESC elements[]={
        {"POSITION",0,DXGI_FORMAT_R32G32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,8,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"COLOR",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,16,D3D11_INPUT_PER_VERTEX_DATA,0}};
    hr=device->CreateInputLayout(elements,3,vs.value->GetBufferPointer(),vs.value->GetBufferSize(),&layout_);if(FAILED(hr))return fail(hr);
    Vertex vertices[4];FillVertices(vertices,1.f);
    const unsigned short indices[]={0,1,2,0,2,3};
    const float identity[]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    D3D11_BUFFER_DESC buffer{};D3D11_SUBRESOURCE_DATA initial{};
    buffer.ByteWidth=sizeof(vertices);buffer.Usage=D3D11_USAGE_DYNAMIC;
    buffer.BindFlags=D3D11_BIND_VERTEX_BUFFER;buffer.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;initial.pSysMem=vertices;
    hr=device->CreateBuffer(&buffer,&initial,&vertices_);if(FAILED(hr))return fail(hr);
    buffer={};buffer.ByteWidth=sizeof(indices);buffer.Usage=D3D11_USAGE_IMMUTABLE;
    buffer.BindFlags=D3D11_BIND_INDEX_BUFFER;initial.pSysMem=indices;
    hr=device->CreateBuffer(&buffer,&initial,&indices_);if(FAILED(hr))return fail(hr);
    buffer.ByteWidth=sizeof(identity);buffer.BindFlags=D3D11_BIND_CONSTANT_BUFFER;initial.pSysMem=identity;
    hr=device->CreateBuffer(&buffer,&initial,&projection_);if(FAILED(hr))return fail(hr);
    D3D11_BLEND_DESC blend{};auto& target=blend.RenderTarget[0];target.BlendEnable=TRUE;
    target.SrcBlend=target.SrcBlendAlpha=D3D11_BLEND_ONE;
    target.DestBlend=target.DestBlendAlpha=D3D11_BLEND_INV_SRC_ALPHA;
    target.BlendOp=target.BlendOpAlpha=D3D11_BLEND_OP_ADD;target.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
    hr=device->CreateBlendState(&blend,&blend_);if(FAILED(hr))return fail(hr);
    D3D11_RASTERIZER_DESC raster{};raster.FillMode=D3D11_FILL_SOLID;raster.CullMode=D3D11_CULL_NONE;raster.DepthClipEnable=TRUE;
    hr=device->CreateRasterizerState(&raster,&raster_);if(FAILED(hr))return fail(hr);
    D3D11_DEPTH_STENCIL_DESC depth{};depth.DepthFunc=D3D11_COMPARISON_ALWAYS;
    depth.FrontFace.StencilFailOp=depth.FrontFace.StencilDepthFailOp=depth.FrontFace.StencilPassOp=D3D11_STENCIL_OP_KEEP;
    depth.FrontFace.StencilFunc=D3D11_COMPARISON_ALWAYS;depth.BackFace=depth.FrontFace;
    hr=device->CreateDepthStencilState(&depth,&depth_);if(FAILED(hr))return fail(hr);
    D3D11_SAMPLER_DESC sampler{};sampler.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.ComparisonFunc=D3D11_COMPARISON_ALWAYS;
    hr=device->CreateSamplerState(&sampler,&sampler_);if(FAILED(hr))return fail(hr);
    return S_OK;
}

HRESULT InkCompositor::Draw(ID3D11DeviceContext* context,ID3D11RenderTargetView* target,
    ID3D11ShaderResourceView* ink,UINT width,UINT height,float opacity) noexcept
{
    if(!context||!target||!ink||!width||!height||!vertex_||!pixel_)return E_INVALIDARG;
    opacity=std::isfinite(opacity)?std::clamp(opacity,0.f,1.f):1.f;
    if(opacity!=opacity_){
        D3D11_MAPPED_SUBRESOURCE mapped{};const HRESULT hr=context->Map(vertices_,0,D3D11_MAP_WRITE_DISCARD,0,&mapped);
        if(FAILED(hr))return hr;
        Vertex vertices[4];FillVertices(vertices,opacity);std::memcpy(mapped.pData,vertices,sizeof(vertices));
        context->Unmap(vertices_,0);opacity_=opacity;
    }
    D3D11_VIEWPORT viewport{};viewport.Width=float(width);viewport.Height=float(height);viewport.MaxDepth=1;
    const UINT stride=sizeof(Vertex),offset=0;const float factor[4]={};
    context->OMSetRenderTargets(1,&target,nullptr);context->OMSetBlendState(blend_,factor,0xffffffff);
    context->OMSetDepthStencilState(depth_,0);context->RSSetState(raster_);context->RSSetViewports(1,&viewport);
    context->IASetInputLayout(layout_);context->IASetVertexBuffers(0,1,&vertices_,&stride,&offset);
    context->IASetIndexBuffer(indices_,DXGI_FORMAT_R16_UINT,0);context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(vertex_,nullptr,0);context->VSSetConstantBuffers(0,1,&projection_);
    context->GSSetShader(nullptr,nullptr,0);context->HSSetShader(nullptr,nullptr,0);context->DSSetShader(nullptr,nullptr,0);
    context->PSSetShader(pixel_,nullptr,0);context->PSSetSamplers(0,1,&sampler_);context->PSSetShaderResources(0,1,&ink);
    context->DrawIndexed(6,0,0);
    ID3D11ShaderResourceView* empty=nullptr;context->PSSetShaderResources(0,1,&empty);
    return S_OK;
}

void InkCompositor::Reset() noexcept
{
    Release(vertex_);Release(pixel_);Release(layout_);Release(vertices_);Release(indices_);Release(projection_);
    Release(blend_);Release(raster_);Release(depth_);Release(sampler_);opacity_=1.f;
}
}
