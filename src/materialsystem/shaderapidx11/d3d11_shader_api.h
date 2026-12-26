// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <mutex>
#include <vector>

#include "d3d11_geometry_buffer.h"
#include "d3d11_material_pipeline.h"
#include "d3d11_shader_device.h"
#include "d3d11_source_mesh.h"
#include "fsr1.h"
#include "screen_fx.h"
#include "materialsystem/imaterialsystem.h"
#include "mathlib/lightdesc.h"
#include "mathlib/vmatrix.h"
#include "renderparm.h"
#include "shaderapi/ishaderapi.h"
#include "shaderapi/ishaderutil.h"

namespace scp::dx11
{
class ShaderAPI final : public IShaderAPI
{
public:
    ShaderAPI(Device& device, ShaderDevice& presentation, IShaderDeviceMgr& manager,
        ShaderShadow& shadow, MaterialPipeline& materials, const IMaterialSystemHardwareConfig& hardware);
    void Connect(CreateInterfaceFn interfaces);
    void ResetDeviceState();
    IScpScreenFX* Effects() { return &m_fx; }
    ID3D11Device* NativeDevice() const { return m_device.GetDevice(); }
    IShaderUtil* Util() const { return m_util; }

    void DrawMesh(SourceMesh& mesh, MaterialPrimitiveType_t primitive, int firstIndex, int count);
    IMesh* CreateStaticMesh(VertexFormat_t format, IMaterial* material);

    void SetViewports( int nCount, const ShaderViewport_t* pViewports ) override;
    int GetViewports( ShaderViewport_t* pViewports, int nMax ) const override;
    double CurrentTime() const override;
    void GetLightmapDimensions( int *w, int *h ) override;
    MaterialFogMode_t GetSceneFogMode( ) override;
    void GetSceneFogColor( unsigned char *rgb ) override;
    void MatrixMode( MaterialMatrixMode_t matrixMode ) override;
    void PushMatrix() override;
    void PopMatrix() override;
    void LoadMatrix( float *m ) override;
    void MultMatrix( float *m ) override;
    void MultMatrixLocal( float *m ) override;
    void GetMatrix( MaterialMatrixMode_t matrixMode, float *dst ) override;
    void LoadIdentity() override;
    void LoadCameraToWorld() override;
    void Ortho( double left, double right, double bottom, double top, double zNear, double zFar ) override;
    void PerspectiveX( double fovx, double aspect, double zNear, double zFar ) override;
    void PickMatrix( int x, int y, int width, int height ) override;
    void Rotate( float angle, float x, float y, float z ) override;
    void Translate( float x, float y, float z ) override;
    void Scale( float x, float y, float z ) override;
    void ScaleXY( float x, float y ) override;
    void Color3f( float r, float g, float b ) override;
    void Color3fv( float const* pColor ) override;
    void Color4f( float r, float g, float b, float a ) override;
    void Color4fv( float const* pColor ) override;
    void Color3ub( unsigned char r, unsigned char g, unsigned char b ) override;
    void Color3ubv( unsigned char const* pColor ) override;
    void Color4ub( unsigned char r, unsigned char g, unsigned char b, unsigned char a ) override;
    void Color4ubv( unsigned char const* pColor ) override;
    void SetVertexShaderConstant( int var, float const* pVec, int numConst, bool bForce) override;
    void SetPixelShaderConstant( int var, float const* pVec, int numConst, bool bForce) override;
    void SetDefaultState() override;
    void GetWorldSpaceCameraPosition( float* pPos ) const override;
    int GetCurrentNumBones() const override;
    int GetCurrentLightCombo() const override;
    MaterialFogMode_t GetCurrentFogType() const override;
    void SetTextureTransformDimension( TextureStage_t textureStage, int dimension, bool projected ) override;
    void DisableTextureTransform( TextureStage_t textureStage ) override;
    void SetBumpEnvMatrix( TextureStage_t textureStage, float m00, float m01, float m10, float m11 ) override;
    void SetVertexShaderIndex( int vshIndex) override;
    void SetPixelShaderIndex( int pshIndex) override;
    void GetBackBufferDimensions( int& width, int& height ) const override;
    int GetMaxLights() const override;
    const LightDesc_t& GetLight( int lightNum ) const override;
    void SetPixelShaderFogParams( int reg ) override;
    void SetVertexShaderStateAmbientLightCube() override;
    void SetPixelShaderStateAmbientLightCube( int pshReg, bool bForceToBlack) override;
    void CommitPixelShaderLighting( int pshReg ) override;
    CMeshBuilder* GetVertexModifyBuilder() override;
    bool InFlashlightMode() const override;
    const FlashlightState_t &GetFlashlightState( VMatrix &worldToTexture ) const override;
    bool InEditorMode() const override;
    MorphFormat_t GetBoundMorphFormat() override;
    void BindStandardTexture( Sampler_t sampler, StandardTextureId_t id ) override;
    ITexture *GetRenderTargetEx( int nRenderTargetID ) override;
    void SetToneMappingScaleLinear( const Vector &scale ) override;
    const Vector &GetToneMappingScaleLinear() const override;
    float GetLightMapScaleFactor() const override;
    void LoadBoneMatrix( int boneIndex, const float *m ) override;
    void PerspectiveOffCenterX( double fovx, double aspect, double zNear, double zFar, double bottom, double top, double left, double right ) override;
    void SetFloatRenderingParameter(int parm_number, float value) override;
    void SetIntRenderingParameter(int parm_number, int value) override;
    void SetVectorRenderingParameter(int parm_number, Vector const &value) override;
    float GetFloatRenderingParameter(int parm_number) const override;
    int GetIntRenderingParameter(int parm_number) const override;
    Vector GetVectorRenderingParameter(int parm_number) const override;
    void SetStencilEnable(bool onoff) override;
    void SetStencilFailOperation(StencilOperation_t op) override;
    void SetStencilZFailOperation(StencilOperation_t op) override;
    void SetStencilPassOperation(StencilOperation_t op) override;
    void SetStencilCompareFunction(StencilComparisonFunction_t cmpfn) override;
    void SetStencilReferenceValue(int ref) override;
    void SetStencilTestMask(uint32 msk) override;
    void SetStencilWriteMask(uint32 msk) override;
    void ClearStencilBufferRectangle( int xmin, int ymin, int xmax, int ymax,int value) override;
    void GetDXLevelDefaults(uint &max_dxlevel,uint &recommended_dxlevel) override;
    const FlashlightState_t &GetFlashlightStateEx( VMatrix &worldToTexture, ITexture **pFlashlightDepthTexture ) const override;
    float GetAmbientLightCubeLuminance() override;
    void GetDX9LightState( LightState_t *state ) const override;
    int GetPixelFogCombo( ) override;
    void BindStandardVertexTexture( VertexTextureSampler_t sampler, StandardTextureId_t id ) override;
    bool IsHWMorphingEnabled( ) const override;
    void GetStandardTextureDimensions( int *pWidth, int *pHeight, StandardTextureId_t id ) override;
    void SetBooleanVertexShaderConstant( int var, BOOL const* pVec, int numBools, bool bForce) override;
    void SetIntegerVertexShaderConstant( int var, int const* pVec, int numIntVecs, bool bForce) override;
    void SetBooleanPixelShaderConstant( int var, BOOL const* pVec, int numBools, bool bForce) override;
    void SetIntegerPixelShaderConstant( int var, int const* pVec, int numIntVecs, bool bForce) override;
    bool ShouldWriteDepthToDestAlpha() const override;
    void PushDeformation( DeformationBase_t const *Deformation ) override;
    void PopDeformation( ) override;
    int GetNumActiveDeformations() const override;
    int GetPackedDeformationInformation( int nMaskOfUnderstoodDeformations, float *pConstantValuesOut, int nBufferSize, int nMaximumDeformations, int *pNumDefsOut ) const override;
    void MarkUnusedVertexFields( unsigned int nFlags, int nTexCoordCount, bool *pUnusedTexCoords ) override;
    void ExecuteCommandBuffer( uint8 *pCmdBuffer ) override;
    void SetStandardTextureHandle( StandardTextureId_t nId, ShaderAPITextureHandle_t nHandle ) override;
    void GetCurrentColorCorrection( ShaderColorCorrectionInfo_t* pInfo ) override;
    void SetPSNearAndFarZ( int pshReg ) override;
    void SetDepthFeatheringPixelShaderConstant( int iConstant, float fDepthBlendScale ) override;
    int GetPixelFogCombo1( bool bSupportsRadial ) override;
    void ClearBuffers( bool bClearColor, bool bClearDepth, bool bClearStencil, int renderTargetWidth, int renderTargetHeight ) override;
    void ClearColor3ub( unsigned char r, unsigned char g, unsigned char b ) override;
    void ClearColor4ub( unsigned char r, unsigned char g, unsigned char b, unsigned char a ) override;
    void BindVertexShader( VertexShaderHandle_t hVertexShader ) override;
    void BindGeometryShader( GeometryShaderHandle_t hGeometryShader ) override;
    void BindPixelShader( PixelShaderHandle_t hPixelShader ) override;
    void SetRasterState( const ShaderRasterState_t& state ) override;
    bool SetMode( void* hwnd, int nAdapter, const ShaderDeviceInfo_t &info ) override;
    void ChangeVideoMode( const ShaderDeviceInfo_t &info ) override;
    StateSnapshot_t TakeSnapshot( ) override;
    void TexMinFilter( ShaderTexFilterMode_t texFilterMode ) override;
    void TexMagFilter( ShaderTexFilterMode_t texFilterMode ) override;
    void TexWrap( ShaderTexCoordComponent_t coord, ShaderTexWrapMode_t wrapMode ) override;
    void CopyRenderTargetToTexture( ShaderAPITextureHandle_t textureHandle ) override;
    void Bind( IMaterial* pMaterial ) override;
    void FlushBufferedPrimitives() override;
    IMesh* GetDynamicMesh( IMaterial* pMaterial, int nHWSkinBoneCount, bool bBuffered, IMesh* pVertexOverride, IMesh* pIndexOverride) override;
    IMesh* GetDynamicMeshEx( IMaterial* pMaterial, VertexFormat_t vertexFormat, int nHWSkinBoneCount, bool bBuffered, IMesh* pVertexOverride, IMesh* pIndexOverride) override;
    bool IsTranslucent( StateSnapshot_t id ) const override;
    bool IsAlphaTested( StateSnapshot_t id ) const override;
    bool UsesVertexAndPixelShaders( StateSnapshot_t id ) const override;
    bool IsDepthWriteEnabled( StateSnapshot_t id ) const override;
    VertexFormat_t ComputeVertexFormat( int numSnapshots, StateSnapshot_t* pIds ) const override;
    VertexFormat_t ComputeVertexUsage( int numSnapshots, StateSnapshot_t* pIds ) const override;
    void BeginPass( StateSnapshot_t snapshot ) override;
    void RenderPass( int nPass, int nPassCount ) override;
    void SetNumBoneWeights( int numBones ) override;
    void SetLight( int lightNum, const LightDesc_t& desc ) override;
    void SetLightingOrigin( Vector vLightingOrigin ) override;
    void SetAmbientLight( float r, float g, float b ) override;
    void SetAmbientLightCube( Vector4D cube[6] ) override;
    void ShadeMode( ShaderShadeMode_t mode ) override;
    void CullMode( MaterialCullMode_t cullMode ) override;
    void ForceDepthFuncEquals( bool bEnable ) override;
    void OverrideDepthEnable( bool bEnable, bool bDepthEnable ) override;
    void SetHeightClipZ( float z ) override;
    void SetHeightClipMode( enum MaterialHeightClipMode_t heightClipMode ) override;
    void SetClipPlane( int index, const float *pPlane ) override;
    void EnableClipPlane( int index, bool bEnable ) override;
    void SetSkinningMatrices() override;
    ImageFormat GetNearestSupportedFormat( ImageFormat fmt, bool bFilteringRequired) const override;
    ImageFormat GetNearestRenderTargetFormat( ImageFormat fmt ) const override;
    bool DoRenderTargetsNeedSeparateDepthBuffer() const override;
    ShaderAPITextureHandle_t CreateTexture( int width, int height, int depth, ImageFormat dstImageFormat, int numMipLevels, int numCopies, int flags, const char *pDebugName, const char *pTextureGroupName ) override;
    void DeleteTexture( ShaderAPITextureHandle_t textureHandle ) override;
    ShaderAPITextureHandle_t CreateDepthTexture( ImageFormat renderTargetFormat, int width, int height, const char *pDebugName, bool bTexture ) override;
    bool IsTexture( ShaderAPITextureHandle_t textureHandle ) override;
    bool IsTextureResident( ShaderAPITextureHandle_t textureHandle ) override;
    void ModifyTexture( ShaderAPITextureHandle_t textureHandle ) override;
    void TexImage2D( int level, int cubeFaceID, ImageFormat dstFormat, int zOffset, int width, int height, ImageFormat srcFormat, bool bSrcIsTiled, void *imageData ) override;
    void TexSubImage2D( int level, int cubeFaceID, int xOffset, int yOffset, int zOffset, int width, int height, ImageFormat srcFormat, int srcStride, bool bSrcIsTiled, void *imageData ) override;
    void TexImageFromVTF( IVTFTexture* pVTF, int iVTFFrame ) override;
    bool TexLock( int level, int cubeFaceID, int xOffset, int yOffset, int width, int height, CPixelWriter& writer ) override;
    void TexUnlock( ) override;
    void TexSetPriority( int priority ) override;
    void BindTexture( Sampler_t sampler, ShaderAPITextureHandle_t textureHandle ) override;
    void SetRenderTarget( ShaderAPITextureHandle_t colorTextureHandle, ShaderAPITextureHandle_t depthTextureHandle) override;
    void ClearBuffersObeyStencil( bool bClearColor, bool bClearDepth ) override;
    void ReadPixels( int x, int y, int width, int height, unsigned char *data, ImageFormat dstFormat ) override;
    void ReadPixels( Rect_t *pSrcRect, Rect_t *pDstRect, unsigned char *data, ImageFormat dstFormat, int nDstStride ) override;
    void FlushHardware() override;
    void BeginFrame() override;
    void EndFrame() override;
    void PresentFrame(bool vsync) { m_fx.Interpolate(vsync); m_fx.PresentBoundary(true); m_materials.Frame(vsync); m_fx.PresentBoundary(false); }
    int SelectionMode( bool selectionMode ) override;
    void SelectionBuffer( unsigned int* pBuffer, int size ) override;
    void ClearSelectionNames( ) override;
    void LoadSelectionName( int name ) override;
    void PushSelectionName( int name ) override;
    void PopSelectionName() override;
    void ForceHardwareSync() override;
    void ClearSnapshots() override;
    void FogStart( float fStart ) override;
    void FogEnd( float fEnd ) override;
    void SetFogZ( float fogZ ) override;
    void SceneFogColor3ub( unsigned char r, unsigned char g, unsigned char b ) override;
    void SceneFogMode( MaterialFogMode_t fogMode ) override;
    bool CanDownloadTextures() const override;
    void ResetRenderState( bool bFullReset) override;
    int GetCurrentDynamicVBSize() override;
    void DestroyVertexBuffers( bool bExitingLevel) override;
    void EvictManagedResources() override;
    void SetAnisotropicLevel( int nAnisotropyLevel ) override;
    void SyncToken( const char *pToken ) override;
    void SetStandardVertexShaderConstants( float fOverbright ) override;
    ShaderAPIOcclusionQuery_t CreateOcclusionQueryObject() override;
    void DestroyOcclusionQueryObject( ShaderAPIOcclusionQuery_t ) override;
    void BeginOcclusionQueryDrawing( ShaderAPIOcclusionQuery_t ) override;
    void EndOcclusionQueryDrawing( ShaderAPIOcclusionQuery_t ) override;
    int OcclusionQuery_GetNumPixelsRendered( ShaderAPIOcclusionQuery_t hQuery, bool bFlush) override;
    void SetFlashlightState( const FlashlightState_t &state, const VMatrix &worldToTexture ) override;
    void ClearVertexAndPixelShaderRefCounts() override;
    void PurgeUnusedVertexAndPixelShaders() override;
    void DXSupportLevelChanged() override;
    void EnableUserClipTransformOverride( bool bEnable ) override;
    void UserClipTransform( const VMatrix &worldToView ) override;
    MorphFormat_t ComputeMorphFormat( int numSnapshots, StateSnapshot_t* pIds ) const override;
    void SetRenderTargetEx( int nRenderTargetID, ShaderAPITextureHandle_t colorTextureHandle, ShaderAPITextureHandle_t depthTextureHandle) override;
    void CopyRenderTargetToTextureEx( ShaderAPITextureHandle_t textureHandle, int nRenderTargetID, Rect_t *pSrcRect, Rect_t *pDstRect) override;
    void CopyTextureToRenderTargetEx( int nRenderTargetID, ShaderAPITextureHandle_t textureHandle, Rect_t *pSrcRect, Rect_t *pDstRect) override;
    void HandleDeviceLost() override;
    void EnableLinearColorSpaceFrameBuffer( bool bEnable ) override;
    void SetFullScreenTextureHandle( ShaderAPITextureHandle_t h ) override;
    void SetFastClipPlane( const float *pPlane ) override;
    void EnableFastClip( bool bEnable ) override;
    void GetMaxToRender( IMesh *pMesh, bool bMaxUntilFlush, int *pMaxVerts, int *pMaxIndices ) override;
    int GetMaxVerticesToRender( IMaterial *pMaterial ) override;
    int GetMaxIndicesToRender( ) override;
    void DisableAllLocalLights() override;
    int CompareSnapshots( StateSnapshot_t snapshot0, StateSnapshot_t snapshot1 ) override;
    IMesh *GetFlexMesh() override;
    void SetFlashlightStateEx( const FlashlightState_t &state, const VMatrix &worldToTexture, ITexture *pFlashlightDepthTexture ) override;
    bool SupportsMSAAMode( int nMSAAMode ) override;
    bool OwnGPUResources( bool bEnable ) override;
    void GetFogDistances( float *fStart, float *fEnd, float *fFogZ ) override;
    void BeginPIXEvent( unsigned long color, const char *szName ) override;
    void EndPIXEvent() override;
    void SetPIXMarker( unsigned long color, const char *szName ) override;
    void EnableAlphaToCoverage() override;
    void DisableAlphaToCoverage() override;
    void ComputeVertexDescription( unsigned char* pBuffer, VertexFormat_t vertexFormat, MeshDesc_t& desc ) const override;
    bool SupportsShadowDepthTextures() override;
    void SetDisallowAccess( bool ) override;
    void EnableShaderShaderMutex( bool ) override;
    void ShaderLock() override;
    void ShaderUnlock() override;
    ImageFormat GetShadowDepthTextureFormat() override;
    bool SupportsFetch4() override;
    void SetShadowDepthBiasFactors( float fShadowSlopeScaleDepthBias, float fShadowDepthBias ) override;
    void BindVertexBuffer( int nStreamID, IVertexBuffer *pVertexBuffer, int nOffsetInBytes, int nFirstVertex, int nVertexCount, VertexFormat_t fmt, int nRepetitions) override;
    void BindIndexBuffer( IIndexBuffer *pIndexBuffer, int nOffsetInBytes ) override;
    void Draw( MaterialPrimitiveType_t primitiveType, int nFirstIndex, int nIndexCount ) override;
    void PerformFullScreenStencilOperation() override;
    void SetScissorRect( const int nLeft, const int nTop, const int nRight, const int nBottom, const bool bEnableScissor ) override;
    bool SupportsCSAAMode( int nNumSamples, int nQualityLevel ) override;
    void InvalidateDelayedShaderConstants() override;
    float GammaToLinear_HardwareSpecific( float fGamma ) const override;
    float LinearToGamma_HardwareSpecific( float fLinear ) const override;
    void SetLinearToGammaConversionTextures( ShaderAPITextureHandle_t hSRGBWriteEnabledTexture, ShaderAPITextureHandle_t hIdentityTexture ) override;
    ImageFormat GetNullTextureFormat() override;
    void BindVertexTexture( VertexTextureSampler_t nSampler, ShaderAPITextureHandle_t textureHandle ) override;
    void EnableHWMorphing( bool bEnable ) override;
    void SetFlexWeights( int nFirstWeight, int nCount, const MorphWeight_t* pWeights ) override;
    void FogMaxDensity( float flMaxDensity ) override;
    void CreateTextures( ShaderAPITextureHandle_t *pHandles, int count, int width, int height, int depth, ImageFormat dstImageFormat, int numMipLevels, int numCopies, int flags, const char *pDebugName, const char *pTextureGroupName ) override;
    void AcquireThreadOwnership() override;
    void ReleaseThreadOwnership() override;
    void EnableBuffer2FramesAhead( bool bEnable ) override;
    void PrintfVA( char *fmt, va_list vargs ) override;
    void Printf( PRINTF_FORMAT_STRING const char *fmt, ... ) override;
    float Knob( char *knobname, float *setvalue) override;
    void OverrideAlphaWriteEnable( bool bEnable, bool bAlphaWriteEnable ) override;
    void OverrideColorWriteEnable( bool bOverrideEnable, bool bColorWriteEnable ) override;
    void ClearBuffersObeyStencilEx( bool bClearColor, bool bClearAlpha, bool bClearDepth ) override;
    void CopyRenderTargetToScratchTexture( ShaderAPITextureHandle_t srcRt, ShaderAPITextureHandle_t dstTex, Rect_t *pSrcRect, Rect_t *pDstRect) override;
    void LockRect( void** pOutBits, int* pOutPitch, ShaderAPITextureHandle_t texHandle, int mipmap, int x, int y, int w, int h, bool bWrite, bool bRead ) override;
    void UnlockRect( ShaderAPITextureHandle_t texHandle, int mipmap ) override;
    void TexLodClamp( int finest ) override;
    void TexLodBias( float bias ) override;
    void CopyTextureToTexture( ShaderAPITextureHandle_t srcTex, ShaderAPITextureHandle_t dstTex ) override;
    int VertexFormatSize( VertexFormat_t vertexFormat ) const override;
    void SceneFogRadial( bool bRadial ) override;
    bool GetSceneFogRadial() override;

private:
    void Unsupported(const char* method) const;
    void Check(HRESULT result, const char* operation) const;
    void ByCurrentTexture(void (*edit)(TextureSampling&, float), float value);
    void UploadTexture(ShaderAPITextureHandle_t handle, int mip, int face, int x, int y,
        int width, int height, ImageFormat format, int stride, const void* data);
    int PrepareContact(const MaterialPass& pass);
    void CommitTransforms();
    void UpdateViewports();
    void CommitVertexLights(bool nativeModel = false);
    void QueueDraw(MaterialPrimitiveType_t primitive, int firstIndex, int count);
    void DrawBoundMaterial();

    struct TextureWrite
    {
        std::vector<std::uint8_t> bytes;
        ShaderAPITextureHandle_t handle = INVALID_SHADERAPI_TEXTURE_HANDLE;
        ImageFormat format = IMAGE_FORMAT_UNKNOWN;
        int mip = 0, face = 0, x = 0, y = 0, width = 0, height = 0;
        UINT pitch = 0;
    };

    Device& m_device;
    ShaderDevice& m_presentation;
    IShaderDeviceMgr& m_manager;
    ShaderShadow& m_shadow;
    MaterialPipeline& m_materials;
    const IMaterialSystemHardwareConfig& m_hardware;
    IFileSystem* m_probeFiles = nullptr;
    IShaderUtil* m_util = nullptr;
    IMaterialSystem* m_materialSystem = nullptr;
    std::array<ShaderViewport_t, D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE> m_viewports;
    int m_viewportCount = 0;
    Fsr1 m_fsr;
    UINT m_sceneWidth = 0, m_sceneHeight = 0;
    MaterialTextures m_pixelTextures{};
    DynamicPassState m_dynamicPass;
    UINT m_stencilReference = 0;
    std::array<ShaderAPITextureHandle_t, TEXTURE_MAX_STD_TEXTURES> m_standardTextures{};
    std::map<ShaderAPITextureHandle_t, TextureSampling> m_sampling;
    TextureWrite m_textureWrite;
    ShaderAPITextureHandle_t m_modifiedTexture = INVALID_SHADERAPI_TEXTURE_HANDLE;
    ShaderAPITextureHandle_t m_colorTarget = SHADER_RENDERTARGET_BACKBUFFER;
    ShaderAPITextureHandle_t m_depthTarget = SHADER_RENDERTARGET_DEPTHBUFFER;
    ScreenFX m_fx{m_device,m_colorTarget,m_depthTarget};
    bool m_srgbWrite = false;
    int m_anisotropy = 1;
    std::array<float, 4> m_clearColor{};
    std::array<float, 4> m_modulation{1, 1, 1, 1};
    std::array<float, MAX_FLOAT_RENDER_PARMS> m_floatParams{};
    std::array<int, MAX_INT_RENDER_PARMS> m_intParams{};
    std::array<Vector, MAX_VECTOR_RENDER_PARMS> m_vectorParams;
    std::array<std::vector<VMatrix>, NUM_MATRIX_MODES> m_matrices;
    MaterialMatrixMode_t m_matrixMode = MATERIAL_MODEL;
    std::array<std::array<float, 12>, NUM_MODEL_TRANSFORMS> m_bones{};
    bool m_matricesDirty = true;
    float m_nearZ = 0.0f;
    float m_farZ = 1.0f;
    std::array<LightDesc_t, 4> m_lights{};
    Vector m_lightingOrigin{0, 0, 0};
    std::array<Vector4D, 6> m_ambient;
    bool m_explicitAmbient = false;
    float m_bakedLightOverbright = OVERBRIGHT;
    Vector m_toneMap{1, 1, 1};
    FlashlightState_t m_flashlight;
    VMatrix m_flashlightTransform;
    ITexture* m_flashlightDepth = nullptr;
    bool m_inFlashlight = false;
    std::array<unsigned char, 3> m_fogColor{};
    MaterialFogMode_t m_fogMode = MATERIAL_FOG_NONE;
    float m_fogStart = 0.0f, m_fogEnd = 0.0f, m_fogZ = 0.0f, m_fogDensity = 1.0f;
    bool m_fogRadial = false;
    std::recursive_mutex m_gpuMutex;
    bool m_shaderMutex = true;
    bool m_accessAllowed = true;
    IMaterial* m_material = nullptr;
    SourceVertexBuffer* m_vertexBuffer = nullptr;
    SourceIndexBuffer* m_indexBuffer = nullptr;
    std::unique_ptr<SourceMesh> m_dynamicMesh, m_batchMesh, m_flexMesh;
    VertexLayout m_drawLayout;
    UINT m_vertexOffset = 0;
    UINT m_indexOffset = 0;
    StateSnapshot_t m_snapshot = -1;
    int m_vertexCombo = 0, m_pixelCombo = 0, m_numBones = 0;
    IndexedMesh m_draw{};
    bool m_rendered = false;
    bool m_commandsSupported = true;
};
}

