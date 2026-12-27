// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
#pragma once
#include <vgui_controls/Panel.h>
#include <filesystem.h>

namespace vgui {
// Native VGUI control. No script VM required. Attach only trusted local UI assets.
class DocumentPanel : public Panel {
    DECLARE_CLASS_SIMPLE(DocumentPanel, Panel);
public:
    DocumentPanel(Panel *parent,const char *name);
    ~DocumentPanel() override;
    bool LoadDocument(IFileSystem *fs,const char *path);
    bool HasDocument() const { return view!=nullptr; }
    bool SetElement(const char *selector,const char *operation,const char *key,const char *value);
    const char *GetElement(const char *selector,const char *operation,const char *key="");
    bool PollEvent(const char *&type,const char *&id,const char *&value);
    void OnCursorMoved(int x,int y) override;
    void OnMouseWheeled(int delta) override;
    void OnMousePressed(MouseCode code) override;
    void OnMouseReleased(MouseCode code) override;
    void OnCursorExited() override;
    void OnKeyTyped(wchar_t ch) override;
    void OnKeyCodePressed(KeyCode code) override;
    void Paint() override;
    // A document drawn in an existing panel's paint pass, without a child VPANEL.
    class Layer;
    static float Scale(int width,int height);
    static void RoundedBox(int radius,int x,int y,int width,int height,Color color);
private:
    struct View;
    View *view=nullptr;
};
class DocumentPanel::Layer {
    View *view=nullptr;
    bool attempted=false;
public:
    Layer()=default;
    Layer(const Layer&)=delete;
    Layer& operator=(const Layer&)=delete;
    ~Layer();
    bool Load(const char *path,const char *variant=nullptr);
    void Set(const char *key,const char *value);
    void Pixels(const char *key,int value);
    void Tint(const char *key,Color value);
    void Number(const char *key,float value);
    void Draw(Panel *host,int x=0,int y=0,int w=-1,int h=-1);
};
}
// ---> Chest-Software
