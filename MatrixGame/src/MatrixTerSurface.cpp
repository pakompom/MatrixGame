// MatrixGame - SR2 Planetary battles engine
// Copyright (C) 2012, Elemental Games, Katauri Interactive, CHK-Games
// Licensed under GPLv2 or any later version
// Refer to the LICENSE file included

#include <new>

#include "MatrixTerSurface.hpp"
#include "MatrixMap.hpp"
#include "MatrixRenderPipeline.hpp"

#include "CFile.hpp"

#include <input.hpp>

CBigIB *CTerSurface::m_BigIB;
CBigVB<CTerSurface::STerSurfVertex> *CTerSurface::m_BigVB;
CBigVB<CTerSurface::STerSurfVertexM> *CTerSurface::m_BigVBM;
CTerSurface *CTerSurface::m_Surfaces;
int CTerSurface::m_SurfacesCnt;

CTerSurface **CTerSurface::m_SurfacesDraw;
int CTerSurface::m_SurfaceLeft;
int CTerSurface::m_SurfaceRite;

CTerSurface::CTerSurface(void) : m_Flags(0), m_Tex(NULL), m_TexGloss(NULL) {
    m_DrawFrameMarker = -1;

    //#ifdef _DEBUG
    //    unstable = 0;
    //#endif
}

CTerSurface::~CTerSurface() {
    if (m_BigVB && m_VertsSource.verts) {
        if (m_BigVB->DelSource(&m_VertsSource)) {
            CBigVB<STerSurfVertex>::DestroyBigVB(m_BigVB);
            m_BigVB = NULL;
        }
        HFree(m_VertsSource.verts, g_MatrixHeap);
    }
    if (m_BigVBM && m_VertsSourceM.verts) {
        if (m_BigVBM->DelSource(&m_VertsSourceM)) {
            CBigVB<STerSurfVertexM>::DestroyBigVB(m_BigVBM);
            m_BigVBM = NULL;
        }
        HFree(m_VertsSourceM.verts, g_MatrixHeap);
    }
    if (m_BigIB && m_IdxsSource.inds) {
        if (m_BigIB->DelSource(&m_IdxsSource)) {
            CBigIB::DestroyBigIB(m_BigIB);
            m_BigIB = NULL;
        }
        HFree(m_IdxsSource.inds, g_MatrixHeap);
    }
}

void CTerSurface::AllocSurfaces(int n) {
    m_SurfacesCnt = n;
    if (n) {
        m_Surfaces = (CTerSurface *)HAlloc(sizeof(CTerSurface) * n, g_MatrixHeap);
        m_SurfacesDraw = (CTerSurface **)HAlloc(sizeof(CTerSurface *) * n, g_MatrixHeap);
    }
    else {
        m_Surfaces = NULL;
        m_SurfacesDraw = NULL;
        return;
    }

    for (int i = 0; i < n; i++) {
        new(&m_Surfaces[i]) CTerSurface();
    }
}

void CTerSurface::ClearSurfaces(void) {
    for (int i = 0; i < m_SurfacesCnt; i++) {
        m_Surfaces[i].~CTerSurface();
    }
    if (m_Surfaces)
        HFree(m_Surfaces, g_MatrixHeap);
    if (m_SurfacesDraw)
        HFree(m_SurfacesDraw, g_MatrixHeap);
    m_Surfaces = nullptr;
    m_SurfacesDraw = nullptr;
    m_SurfacesCnt = 0;
}

void CTerSurface::Load(int i, MapReader raw) {
    auto &surface = m_Surfaces[i];
    surface.LoadGeometry(raw, surface.m_VertsSource, m_BigVB);
}

void CTerSurface::LoadM(int i, MapReader raw) {
    auto &surface = m_Surfaces[i];
    SETFLAG(surface.m_Flags, SURFF_MACRO);
    surface.LoadGeometry(raw, surface.m_VertsSourceM, m_BigVBM);
}

template<class Vertex>
void CTerSurface::LoadGeometry(MapReader &raw, SBigVBSource<Vertex> &source, CBigVB<Vertex> *&buffer) {
    constexpr bool macro = std::is_same_v<Vertex, STerSurfVertexM>;
    const auto texture = g_MatrixMap->IdsGet(raw.read<int>());
    m_Index = raw.read<int>();
    m_Color = raw.read<DWORD>();
    if (m_Color == 0xFFFFFFFF)
        SETFLAG(m_Flags, SURFF_WHITE);

    std::wstring name = texture.GetStrPar(0, L"?");
    m_Tex = (CTextureManaged *)g_Cache->Get(CacheClass::TextureManaged, name.c_str());
    const int params = texture.GetCountPar(L"?");
    for (int i = 1; i < params; ++i) {
        const auto param = texture.GetStrPar(i, L"?");
        const auto key = param.GetStrPar(0, L"=");
        const auto value = param.GetStrPar(1, L"=");
        if (g_Config.m_LandTexturesGloss && PAR_TOP_TEX_GLOSS == key && !value.empty()) {
            std::wstring gloss;
            CacheReplaceFileNameAndExt(gloss, name.c_str(), value.c_str());
            if (CFile::FileExist(name, gloss.c_str(), L"png~dds")) {
                m_TexGloss = (CTextureManaged *)g_Cache->Get(CacheClass::TextureManaged, gloss.c_str());
                SETFLAG(m_Flags, SURFF_GLOSS);
            }
        }
    }

    const auto count = raw.read<DWORD>();
    const auto indexBytes = raw.read<DWORD>();
    const auto groups = raw.read<DWORD>();
    m_DispX = raw.read<float>();
    m_DispY = raw.read<float>();
    // Normals are derived from terrain heights. Macro surfaces carry a second UV pair.
    constexpr auto vertexBytes = macro ? 32u : 24u;
    if (count > INT32_MAX / sizeof(Vertex) || indexBytes > INT32_MAX || indexBytes % sizeof(WORD) ||
        std::uint64_t(count) * vertexBytes + indexBytes + std::uint64_t(groups) * sizeof(DWORD) > raw.remaining())
        throw std::runtime_error("Invalid surface geometry");

    if (!buffer)
        buffer = CBigVB<Vertex>::NewBigVB(g_MatrixHeap);
    source.size = sizeof(Vertex) * count;
    source.verts = static_cast<Vertex *>(HAlloc(source.size, g_MatrixHeap));
    for (DWORD i = 0; i < count; ++i) {
        auto &v = source.verts[i];
        v.p = raw.read<D3DXVECTOR3>();
        g_MatrixMap->GetNormal(&v.n, v.p.x, v.p.y);
        v.color = raw.read<DWORD>();
        v.tu = raw.read<float>();
        v.tv = raw.read<float>();
        if constexpr (macro) {
            v.tum = raw.read<float>();
            v.tvm = raw.read<float>();
        }
        if (v.tv < 0 || v.tv > 1)
            SETFLAG(m_Flags, SURFF_WRAPY);
    }
    buffer->AddSource(&source);

    m_IdxsSource.size = indexBytes;
    m_IdxsSource.inds = static_cast<WORD *>(HAlloc(indexBytes, g_MatrixHeap));
    std::memcpy(m_IdxsSource.inds, raw.take(indexBytes), indexBytes);
    if (!m_BigIB)
        m_BigIB = CBigIB::NewBigIB(g_MatrixHeap);
    m_BigIB->AddSource(&m_IdxsSource);

    for (DWORD i = 0; i < groups; ++i)
        g_MatrixMap->RequireGroup(raw.read<int>())->AddSurface(this);
}

void CTerSurface::SetFVF(void) {
    g_D3DD->SetFVF(STerSurfVertex::FVF);
}

void CTerSurface::SetFVFM(void) {
    g_D3DD->SetFVF(STerSurfVertexM::FVF);
}

void CTerSurface::BeforeDraw(void) {
    if (m_DrawFrameMarker == g_MatrixMap->GetCurrentFrame())
        return;
    m_DrawFrameMarker = g_MatrixMap->GetCurrentFrame();

    if (m_BigVB)
        m_VertsSource.Prepare(m_BigVB);
    if (m_BigVBM)
        m_VertsSourceM.Prepare(m_BigVBM);

    m_IdxsSource.Prepare(m_BigIB);

    m_Tex->Preload();
    if (m_TexGloss)
        m_TexGloss->Preload();

    bool noleft = (m_SurfaceLeft <= 0);
    bool norite = (m_SurfaceRite >= m_SurfacesCnt);

    if (m_SurfaceLeft == m_SurfaceRite) {
        m_SurfacesDraw[m_SurfaceLeft] = this;
        ++m_SurfaceRite;
        return;
    }
    // seek index
    int idx;
    int idx0 = m_SurfaceLeft;
    int idx1 = m_SurfaceRite;
    for (;;) {
        idx = ((idx1 - idx0) >> 1) + idx0;

        if (m_Index < m_SurfacesDraw[idx]->m_Index) {
            // left
            if (idx == idx0)
                break;
            idx1 = idx;
        }
        else {
            // rite
            ++idx;
            if (idx == idx1)
                break;
            idx0 = idx;
        }
    }

    if (noleft && norite) {
        if (idx == m_SurfaceRite)
            return;  // far object
        --m_SurfaceRite;
        norite = false;
        goto insert;
    }

    if (!norite && (idx == m_SurfaceRite)) {
        ++m_SurfaceRite;
        m_SurfacesDraw[idx] = this;
    }
    else if (!noleft && (idx == m_SurfaceLeft)) {
        --m_SurfaceLeft;
        m_SurfacesDraw[idx - 1] = this;
    }
    else {
    insert:
        int lc = (idx - m_SurfaceLeft);
        int rc = (m_SurfaceRite - idx);
        bool expand_left = norite || ((lc <= rc) && !noleft);

        if (expand_left) {
            std::memmove(&m_SurfacesDraw[m_SurfaceLeft - 1], &m_SurfacesDraw[m_SurfaceLeft], sizeof(CTerSurface *) * lc);
            --m_SurfaceLeft;
            m_SurfacesDraw[idx - 1] = this;
        }
        else {
            std::memmove(&m_SurfacesDraw[idx + 1], &m_SurfacesDraw[idx], sizeof(*m_SurfacesDraw) * rc);
            ++m_SurfaceRite;
            m_SurfacesDraw[idx] = this;
        }
    }
}

void CTerSurface::DrawAll(void) {
    // g_D3DD->SetRenderState(D3DRS_FILLMODE, D3DFILL_WIREFRAME);

    g_D3DD->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    g_D3DD->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);

    for (int i = m_SurfaceLeft; i < m_SurfaceRite; ++i) {
#ifdef _DEBUG
        if (g_MatrixMap->m_VKeyDown == Input::Key::Digit0) {}
        else
#endif

            m_SurfacesDraw[i]->Draw();
    }

    g_D3DD->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    g_D3DD->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);

    g_D3DD->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
}

void CTerSurface::Draw(void) {
    //#ifdef _DEBUG
    //    if (unstable)
    //    {
    //        if (g_MatrixMap->GetTime() & 1) return;
    //    }
    //#endif

    int vbase = -1;
    int vcnt;
    if (FLAG(m_Flags, SURFF_MACRO)) {
        if (m_BigVBM) {
            vbase = m_VertsSourceM.Select(m_BigVBM);
            vcnt = m_VertsSourceM.size / sizeof(STerSurfVertexM);
            SetFVFM();
        }
    }
    else {
        if (m_BigVB) {
            vbase = m_VertsSource.Select(m_BigVB);
            vcnt = m_VertsSource.size / sizeof(STerSurfVertex);
            SetFVF();
        }
    }

    if (vbase < 0)
        return;

    int ibase = m_IdxsSource.Select(m_BigIB);
    if (ibase < 0)
        return;

    D3DMATRIX m;
    m = g_MatrixMap->GetIdentityMatrix();
    m._41 = m_DispX;
    m._42 = m_DispY;

    ASSERT_DX(g_D3DD->SetTransform(D3DTS_WORLD, &m));

    g_D3DD->SetRenderState(D3DRS_TEXTUREFACTOR, m_Color);

    int type = m_Flags & SURF_FLAG_MASK;

    // static int iii =0;
    // if (g_MatrixMap->m_KeyDown && g_MatrixMap->m_KeyScan == KEY_F7) {iii--;g_MatrixMap->m_KeyDown = false;}
    // if (g_MatrixMap->m_KeyDown && g_MatrixMap->m_KeyScan == KEY_F8) {iii++;g_MatrixMap->m_KeyDown = false;}

    for (int pass = 0; pass < g_Render->m_TerSurfPass[type]; ++pass) {
        g_Render->m_TerSurfTex[type](m_Tex, m_TexGloss, pass);
        g_Render->m_TerSurf[type](pass, FLAG(m_Flags, SURFF_WRAPY));

        // if (iii == m_Index)
        {
            // ASSERT_DX(g_D3DD->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,vbase,0,vcnt, ibase, m_IdxsSource.size / (3 *
            // sizeof(WORD))));
            ASSERT_DX(g_D3DD->DrawIndexedPrimitive(D3DPT_TRIANGLESTRIP, vbase, 0, vcnt, ibase,
                                                   m_IdxsSource.size / sizeof(WORD) - 2));
        }
    }
    g_Render->m_TerSurfClear[type]();
}
