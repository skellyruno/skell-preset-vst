#include "ChainPanel.h"
#include "Theme.h"
#include <cmath>
#include <memory>

bool ChainPanel::isInterestedInFileDrag(const juce::StringArray& files){
    return files.size()==1&&juce::File(files[0]).hasFileExtension("skellpreset;fst;vstpreset;vst3");
}
void ChainPanel::fileDragMove(const juce::StringArray& files,int,int y){
    fileHover=isInterestedInFileDrag(files);const int row=rowAt(y);
    fileTarget=fileHover&&row>=0&&row<mainSlotCount()?mainSlotIdAt(row):-1;repaint();
}
void ChainPanel::fileDragExit(const juce::StringArray&){fileHover=false;fileTarget=-1;repaint();}
void ChainPanel::filesDropped(const juce::StringArray& files,int x,int y){
    if(!isInterestedInFileDrag(files)){fileDragExit(files);return;}
    fileDragMove(files,x,y);const int target=fileTarget;
    fileDragExit(files);if(onFileDrop)onFileDrop(juce::File(files[0]),target);
}
void ChainPanel::paintOverChildren(juce::Graphics& g){
    if(!fileHover)return;
    Theme::selectFor(processor.state);g.setColour(Theme::green.withAlpha(.8f));
    g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(2.f),8.f,2.f);
    const auto row=matchFeedbackBounds(fileTarget);if(fileTarget>=0&&!row.isEmpty()){
        g.setColour(Theme::green.withAlpha(.16f));g.fillRoundedRectangle(row.toFloat(),6.f);
        g.setColour(Theme::green);g.drawRoundedRectangle(row.toFloat().reduced(1.f),6.f,1.5f);
    }
}

// A sibling of the rack, not a clipped child of it. Same theme-native
// menu and action mapping at every host scale, with an outside-click dismissal.
struct ChainPanel::ContextOverlay final : juce::Component {
    explicit ContextOverlay(ChainPanel& p):owner(p) {setOpaque(false);}
    ChainPanel& owner;
    juce::Rectangle<int> menu;
    void paint(juce::Graphics& g) override {
        if(!owner.contextOpen)return;
        Theme::selectFor(owner.processor.state);
        juce::Graphics::ScopedSaveState save(g);
        g.setOrigin(menu.getX()-7,menu.getY()-owner.contextTop);
        owner.paintContextMenu(g);
    }
    int action(juce::Point<int> p) const {
        return ChainPanel::contextActionAt(p.x-menu.getX()+7,p.y-menu.getY()+owner.contextTop,owner.contextTop);
    }
    void mouseDown(const juce::MouseEvent& e) override {
        if(!e.mods.isLeftButtonDown() || e.mods.isPopupMenu()){owner.dismissContext();return;}
        const int n=action(e.getPosition());
        if(n<0)owner.dismissContext();else owner.selectContextAction(n);
    }
    void mouseMove(const juce::MouseEvent& e) override {
        const int n=action(e.getPosition()),hover=owner.contextActionEnabled(n)?n:-1;
        if(hover!=owner.contextHover){owner.contextHover=hover;repaint(menu);}
        setMouseCursor(hover>=0?juce::MouseCursor::PointingHandCursor:juce::MouseCursor::NormalCursor);
    }
    void mouseExit(const juce::MouseEvent&) override {owner.contextHover=-1;repaint(menu);}
    void mouseWheelMove(const juce::MouseEvent&,const juce::MouseWheelDetails&) override {owner.dismissContext();}
};
void ChainPanel::dismissContext(){
    contextOpen=false;contextHover=-1;
    if(contextOverlay)contextOverlay->setVisible(false);
    repaint();
}
bool ChainPanel::contextMenuBesideRackForTest() const {
    return contextOverlay&&contextOverlay->isVisible()&&
        (contextOverlay->menu.getX()>=getRight() || contextOverlay->menu.getRight()<=getX());
}
ChainPanel::ChainPanel(SkellPresetAudioProcessor& p):processor(p) {
    setWantsKeyboardFocus(true);
    setTooltip("Wheel on effect: move it. Side rail: scroll rack. Shift + wheel: scroll anywhere.");
}
ChainPanel::~ChainPanel(){dismissContext();finishWetGesture();}
void ChainPanel::finishWetGesture(){
    if(wetDragSlot>=0){
        if(auto* p=processor.state.getParameter("s"+juce::String(wetDragSlot+1)+"_wet"))
            p->endChangeGesture();
        wetDragSlot=-1;
    }
}
void ChainPanel::cancelPointerGestures(){
    finishWetGesture();
    pendingFrom=dragFrom=dragTo=pendingPhysical=-1;
    dragging=false;dockingDrag=false;railDragging=false;
    hoveredWetSlot=-1;hoveredRow=-1;railHovered=false;
    setMouseCursor(juce::MouseCursor::NormalCursor);
}
void ChainPanel::visibilityChanged(){
    if(!isVisible()){
        cancelPointerGestures();
        dismissContext();
        wheelTargetSlot=-1;railWheelCarry=effectWheelCarry=0.f;
    }
}
float ChainPanel::slotWet(int physicalSlot) const noexcept {
    if(physicalSlot<0 || physicalSlot>=SkellPresetAudioProcessor::slotCount)return 0.f;
    const auto* value=processor.state.getRawParameterValue(
        "s"+juce::String(physicalSlot+1)+"_wet");
    return value?juce::jlimit(0.f,1.f,value->load()):0.f;
}
void ChainPanel::setSlotWet(int physicalSlot,float amount) {
    if(physicalSlot<0 || physicalSlot>=SkellPresetAudioProcessor::slotCount)return;
    const auto name="s"+juce::String(physicalSlot+1)+"_wet";
    if(auto* parameter=processor.state.getParameter(name)) {
        // Retain the original host automation ID and physical 0..1 range.
        const float next=std::isfinite(amount)?juce::jlimit(0.f,1.f,amount):slotWet(physicalSlot);
        parameter->setValueNotifyingHost(parameter->convertTo0to1(next));
    }
    visualSnapshotValid=false;
    repaint();
}
void ChainPanel::toggleSlotPower(int physicalSlot) {
    if(physicalSlot<0 || physicalSlot>=SkellPresetAudioProcessor::slotCount ||
       processor.slotType(physicalSlot)==SkellPresetAudioProcessor::Empty)return;
    const auto* value=processor.state.getRawParameterValue(
        "s"+juce::String(physicalSlot+1)+"_on");
    if(onBeforeRemove)onBeforeRemove();
    processor.setSlotOn(physicalSlot,!(value && value->load()>.5f));
    if(onAfterRemove)onAfterRemove();
    visualSnapshotValid=false;
    repaint();
}
bool ChainPanel::selectAndReplace(int visualRow) {
    if(visualRow<0 || visualRow>=mainSlotCount())return false;
    const int slot=mainSlotIdAt(visualRow);
    selected=slot;
    if(onSelection)onSelection(slot);
    if(onReplaceRequest)onReplaceRequest(slot);
    repaint();
    return (bool)onReplaceRequest;
}
bool ChainPanel::testRackControlsAndWet() {
    const int id=mainSlotIdAt(0);
    if(processor.slotType(id)==SkellPresetAudioProcessor::Empty)return false;
    const float previous=slotWet(id);
    const bool hiddenAtIdle=!wetReadoutVisibleForTest(id);
    const auto* enabled=processor.state.getRawParameterValue(
        "s"+juce::String(id+1)+"_on");
    if(!enabled)return false;
    const bool wasOn=enabled->load()>.5f;
    // The visible integer 0–100% is only a formatter; prove its endpoints
    // and fine values still map to the continuous 0.0–1.0 DSP wet parameter.
    setSlotWet(id,0.f);
    const bool zero=std::abs(slotWet(id))<.001f;
    setSlotWet(id,.01f);
    const bool onePercent=std::abs(slotWet(id)-.01f)<.001f;
    setSlotWet(id,1.f);
    const bool hundred=std::abs(slotWet(id)-1.f)<.001f;
    setSlotWet(id,.375f);
    const bool correctWet=zero && onePercent && hundred &&
        std::abs(slotWet(id)-.375f)<.001f;
    toggleSlotPower(id);
    const bool correctToggle=(enabled->load()>.5f)!=wasOn;
    setSlotWet(id,previous);
    processor.setSlotOn(id,wasOn);
    const bool correctRestore=std::abs(slotWet(id)-previous)<.001f &&
        (enabled->load()>.5f)==wasOn;
    return hiddenAtIdle && correctWet && correctToggle && correctRestore;
}
juce::RangedAudioParameter* ChainPanel::sidechainParameter(int physicalSlot) const {
    if(physicalSlot<0 || physicalSlot>=SkellPresetAudioProcessor::slotCount)return nullptr;
    const int type=processor.slotType(physicalSlot);
    if(!SkellPresetAudioProcessor::supportsEffectSidechain(type))return nullptr;
    return processor.state.getParameter("s"+juce::String(physicalSlot+1)+"_"+
        SkellPresetAudioProcessor::sidechainEnableSuffix(type));
}
bool ChainPanel::sidechainLinked(int physicalSlot) const {
    const auto* p=sidechainParameter(physicalSlot);
    return p && p->getValue()>.5f;
}
bool ChainPanel::toggleSidechainLink(int physicalSlot) {
    auto* p=sidechainParameter(physicalSlot);
    if(!p)return false;
    p->beginChangeGesture();
    p->setValueNotifyingHost(p->getValue()>.5f?0.f:1.f);
    p->endChangeGesture();
    visualSnapshotValid=false;
    repaint();
    return true;
}
namespace {
constexpr int rowStart=47, rowStep=51, rowHeight=45;
constexpr int addTop=472, addHeight=33;
constexpr int dockTop=510;
}
juce::Rectangle<int> ChainPanel::matchFeedbackBounds(int physicalSlot) const {
    if(physicalSlot<0)return {10,4,196,36};
    for(int row=scrollOffset;row<juce::jmin(mainSlotCount(),scrollOffset+visibleRows);++row)
        if(mainSlotIdAt(row)==physicalSlot)return {10,rowStart+(row-scrollOffset)*rowStep,196,rowHeight};
    return {};
}
void ChainPanel::openSidechainTargets() {
    cancelPointerGestures();
    if(onRoutingRequest)onRoutingRequest(-1);
}
bool ChainPanel::testSidechainDock() {
    bool found=false;
    for(int row=0;row<mainSlotCount();++row) {
        const int id=mainSlotIdAt(row);
        auto* p=sidechainParameter(id);
        if(!p) {
            if(toggleSidechainLink(id))return false;
            continue;
        }
        found=true;
        const bool old=sidechainLinked(id);
        const float oldWet=slotWet(id);
        const int oldType=processor.slotType(id);
        const auto orderBefore=mainSlotIdAt(row);
        const bool changed=toggleSidechainLink(id) && sidechainLinked(id)!=old;
        const bool restored=toggleSidechainLink(id) && sidechainLinked(id)==old;
        if(!changed || !restored || slotWet(id)!=oldWet ||
           processor.slotType(id)!=oldType || mainSlotIdAt(row)!=orderBefore)return false;
    }
    return found;
}
void ChainPanel::clampScroll() {
    scrollOffset=juce::jlimit(0,juce::jmax(0,mainSlotCount()-visibleRows),scrollOffset);
}
int ChainPanel::rowAt(int y) const {
    const int relative=y-rowStart;
    if(relative<0||relative>=rowStep*SkellPresetAudioProcessor::slotCount)return -1;
    if(relative%rowStep>=rowHeight || relative/rowStep>=visibleRows)return -1;
    const int idx=scrollOffset+relative/rowStep;
    return idx<mainSlotCount()?idx:-1;
}
int ChainPanel::mainSlotCount() const noexcept {
    int count=0;
    for(int pos=0;pos<processor.activeSlotCount();++pos)
        if(processor.auxLane(processor.slotIdAt(pos))==0)++count;
    return count;
}
int ChainPanel::physicalPosition(int row) const noexcept {
    if(row<0)return -1;
    for(int pos=0;pos<processor.activeSlotCount();++pos)
        if(processor.auxLane(processor.slotIdAt(pos))==0&&row--==0)return pos;
    return -1;
}
int ChainPanel::mainSlotIdAt(int row) const noexcept {
    const auto pos=physicalPosition(row);return pos>=0?processor.slotIdAt(pos):-1;
}
void ChainPanel::paint(juce::Graphics& g) {
    Theme::selectFor(processor.state);
    Theme::panelBox(g,getLocalBounds().toFloat(),9.f);
    Theme::workspaceFrame(g,getLocalBounds().toFloat());
    // Hardware rack rails are deliberately outside the draggable module faces.
    g.setColour(Theme::stroke.withAlpha(.40f));
    g.drawLine(5.f,42.f,5.f,467.f,.8f);
    g.drawLine((float)getWidth()-5.f,42.f,(float)getWidth()-5.f,467.f,.8f);
    for(float y:{44.f,462.f})for(float x:{5.f,211.f}) {
        g.setColour(Theme::bg);g.fillEllipse(x-2.f,y-2.f,4.f,4.f);
        g.setColour(Theme::muted.withAlpha(.40f));g.drawEllipse(x-2.f,y-2.f,4.f,4.f,.8f);
    }
    clampScroll();
    const int active=mainSlotCount();
    int links=0,occupied=0;
    for(int row=0;row<active;++row){
        const int id=mainSlotIdAt(row);
        if(processor.slotType(id)!=SkellPresetAudioProcessor::Empty)++occupied;
        if(sidechainLinked(id))++links;
    }
    Theme::fittedText(g,"EFFECT RACK",{12,7,82,20},11.5f,Theme::white,true);
    Theme::text(g,dockingDrag?juce::String("RELEASE TO DOCK"):
        juce::String(occupied)+" OF "+juce::String(active)+" USED",
        {12,27,82,14},9.f,dockingDrag?Theme::green:Theme::muted);
    for(int visual=0;visual<visibleRows && scrollOffset+visual<active;++visual) {
        const int row=scrollOffset+visual;
        const int slot=mainSlotIdAt(row),top=rowStart+rowStep*visual;
        auto box=juce::Rectangle<float>(10.f,(float)top,196.f,(float)rowHeight);
        auto* on=processor.state.getRawParameterValue("s"+juce::String(slot+1)+"_on");
        const int type=processor.slotType(slot);
        const bool enabled=on && on->load()>.5f && type!=0;
        const bool focused=selected==slot;
        const bool hovering=hoveredRow==row;
        const bool missing=processor.missingHostedVST3(slot);
        const auto face=missing?Theme::panelAlt.interpolatedWith(Theme::red,.13f):Theme::panelAlt;
        g.setGradientFill(juce::ColourGradient(
            face.brighter(focused?.105f:hovering?.085f:.065f),
            box.getTopLeft(),face.darker(row%2?.12f:.18f),
            box.getBottomRight(),false));
        g.fillRoundedRectangle(box,6.f);
        // A single machined edge and inset glint instead of thick neon
        // outlines around every rack row.
        g.setColour(missing?Theme::red.withAlpha(.85f):focused?Theme::stroke.brighter(.38f).withAlpha(.90f):
                    hovering?Theme::stroke.withAlpha(.85f):
                             Theme::stroke.withAlpha(.50f));
        g.drawRoundedRectangle(box.reduced(.65f),6.f,focused?1.2f:.85f);
        g.setColour(Theme::white.withAlpha(focused?.12f:.045f));
        g.drawLine(box.getX()+13.f,box.getY()+1.4f,
                   box.getRight()-13.f,box.getY()+1.4f,.65f);
        if(focused){
            g.setColour(Theme::green.withAlpha(.79f));
            g.fillRoundedRectangle(box.getX()+2.f,box.getY()+8.f,
                                   1.6f,box.getHeight()-16.f,.8f);
        }
        if(dragging && dragTo==row) {
            g.setColour(Theme::green);g.fillRoundedRectangle(10.f,(float)top-2.f,196.f,2.5f,1.f);
        }
        g.setColour(Theme::muted.withAlpha(focused?.72f:.44f));
        for(int dot=0;dot<6;dot++)g.fillEllipse(18.f+(dot%2)*4.f,(float)top+12.f+(dot/2)*4.f,1.6f,1.6f);
        Theme::text(g,juce::String(row+1).paddedLeft('0',2),{32,top+9,21,18},11.5f,Theme::muted,true);
        if(type==SkellPresetAudioProcessor::Empty) {
            Theme::fittedText(g,"Add effect",{61,top+8,110,19},
                11.6f,Theme::muted,true);
            const float px=193.f,py=(float)top+19.f;
            g.setColour(Theme::muted.withAlpha(focused?.95f:.62f));
            g.drawEllipse(px-9.f,py-9.f,18.f,18.f,1.f);
            g.drawLine(px-5.f,py,px+5.f,py,1.5f);
            g.drawLine(px,py-5.f,px,py+5.f,1.5f);
            continue;
        }
        // Link state is the real host parameter, not a separate UI-only map.
        const bool canLink=sidechainParameter(slot)!=nullptr;
        const bool linked=canLink && sidechainLinked(slot);
        if(linked) {
            const auto ink=linked?Theme::green:Theme::muted;
            g.setColour(ink.withAlpha(linked?.93f:.53f));
            g.drawLine(5.f,(float)top+37.f,13.f,(float)top+37.f,1.2f);
            g.fillEllipse(15.f,(float)top+34.f,5.f,5.f);
            // Cable endpoint is the only secondary row indicator.
        }
        // Removal is deliberately context-menu / keyboard only. Do not
        // leave an invisible destructive hit target under the drag handle.
        // Shorten native rack labels only; original names, IDs and hosted
        // vendor identities remain intact everywhere else.
        juce::String compact=processor.moduleDisplayName(type);
        if(type==SkellPresetAudioProcessor::ExternalVST3) {
            compact=processor.hostedVST3Name(slot);
            if(compact.isEmpty())compact="VST3 INSERT";
            if(missing)compact="MISSING / "+compact;
        } else {
            if(compact.startsWith("Skelly "))compact=compact.substring(7);
            if(compact=="Compressor Classic")compact="Comp Classic";
        }
        const auto labelColour=missing?Theme::red:(enabled?Theme::white:Theme::muted);
        Theme::fittedText(g,compact,{52,top+6,97,26},12.f,labelColour,focused);
        const float cx=165.f, cy=(float)top+19.f;
        const float wet=slotWet(slot);
        // Empty physical slots have no audible wet blend. Don't show a
        // meaningless 100% or a functional-looking dial on an empty row.
        if(type!=SkellPresetAudioProcessor::Empty) {
        // Recessed FL-inspired wet dial, with bone-white marker and true arc.
        g.setColour(Theme::bg.withAlpha(.94f));
        g.fillEllipse(cx-12.f,cy-11.f,24.f,24.f);
        g.setGradientFill(juce::ColourGradient(Theme::stroke.brighter(.24f),cx-6.f,cy-11.f,Theme::bg,cx+6.f,cy+11.f,false));
        g.fillEllipse(cx-11.6f,cy-11.6f,23.2f,23.2f);
        g.setColour(Theme::bg);g.fillEllipse(cx-9.8f,cy-9.8f,19.6f,19.6f);
        g.setColour(Theme::stroke.withAlpha(.81f));
        g.drawEllipse(cx-11.1f,cy-11.1f,22.2f,22.2f,.9f);
        juce::Path baseArc,valueArc;
        constexpr float pi=juce::MathConstants<float>::pi;
        constexpr float a0=1.24f*pi, a1=2.76f*pi;
        baseArc.addCentredArc(cx,cy,8.45f,8.45f,0.f,a0,a1,true);
        valueArc.addCentredArc(cx,cy,8.45f,8.45f,0.f,a0,a0+(a1-a0)*wet,true);
        g.setColour(Theme::muted.withAlpha(.27f));
        g.strokePath(baseArc,juce::PathStrokeType(2.2f));
        if(wet>.001f) {
            g.setColour((enabled?Theme::green:Theme::muted).withAlpha(enabled?.84f:.36f));
            g.strokePath(valueArc,juce::PathStrokeType(2.45f));
        }
        const float angle=a0+(a1-a0)*wet;
        g.setGradientFill(juce::ColourGradient(Theme::panelAlt.brighter(.42f),cx-4.f,cy-5.f,Theme::bg,cx+5.f,cy+6.f,false));
        g.fillEllipse(cx-6.5f,cy-6.5f,13.f,13.f);
        g.setColour(Theme::stroke.withAlpha(.75f));g.drawEllipse(cx-6.5f,cy-6.5f,13.f,13.f,.65f);
        g.setColour(enabled?Theme::white:Theme::muted);
        g.drawLine(cx+std::sin(angle)*3.5f,cy-std::cos(angle)*3.5f,
                   cx+std::sin(angle)*6.8f,cy-std::cos(angle)*6.8f,1.35f);
        // The 0-100 readout appears ONLY while hovering/dragging this
        // particular wet dial; it is the same host-automated normalized wet.
        if(wetReadoutVisibleForTest(slot))
            Theme::text(g,juce::String(juce::roundToInt(wet*100.f))+"%",
                {148,top+31,35,13},9.6f,enabled?Theme::green:Theme::muted,
                true,juce::Justification::centred);
        }
        // Hit target is wider than the dot, for usable control at 70% scale.
        const float px=193.f,py=cy;
        if(enabled) {
            g.setColour(Theme::green.withAlpha(.13f));
            g.fillEllipse(px-9.5f,py-9.5f,19.f,19.f);
        }
        g.setColour(Theme::bg);
        g.fillEllipse(px-6.2f,py-6.2f,12.4f,12.4f);
        g.setColour(enabled?Theme::green.withAlpha(.90f):Theme::stroke.brighter(.3f));
        g.drawEllipse(px-6.2f,py-6.2f,12.4f,12.4f,1.25f);
        g.setColour(enabled?Theme::green.brighter(.22f):Theme::muted.withAlpha(.28f));
        g.setGradientFill(juce::ColourGradient((enabled?Theme::green.brighter(.32f):Theme::muted.withAlpha(.27f)),px-1.6f,py-2.5f,(enabled?Theme::green.darker(.50f):Theme::bg),px+2.f,py+3.f,false));
        g.fillEllipse(px-3.55f,py-3.55f,7.1f,7.1f);
        // Rack face intentionally has no per-effect audio-level dashes.
        // Audio meters remain available in the dedicated main/scope views.
    }
    if(active>visibleRows) {
        // Fixed, readable scroll indicator across all three themes.
        const float railY=(float)rowStart,railH=(float)visibleRows*rowStep-4.f;
        const float thumbH=railH*(float)visibleRows/(float)active;
        const float y=railY+(railH-thumbH)*(float)scrollOffset/(float)(active-visibleRows);
        g.setColour(Theme::panelAlt.brighter(.08f));
        g.fillRoundedRectangle(208.f,railY,4.f,railH,2.f);
        g.setColour((railHovered || railDragging ? Theme::green : Theme::stroke)
            .withAlpha(.62f));
        g.drawRoundedRectangle(208.f,railY,4.f,railH,2.f,.65f);
        g.setColour(Theme::muted.withAlpha(railDragging?.85f:railHovered?.60f:.30f));
        g.fillRoundedRectangle(208.f,y,4.f,thumbH,2.f);
    }
    const auto add=juce::Rectangle<float>(10.f,(float)addTop,196.f,(float)addHeight);
    g.setColour(Theme::panelAlt.withAlpha(.78f));g.fillRoundedRectangle(add,6.f);
    g.setColour(Theme::stroke.withAlpha(.90f));g.drawRoundedRectangle(add,6.f,1.f);
    const int allocated=processor.activeSlotCount();
    Theme::fittedText(g,allocated==16?juce::String("16/16 SLOTS ALLOCATED"):"+ ADD SLOT  /  "+juce::String(16-allocated)+" MORE",
        {18,addTop+5,180,23},11.6f,allocated==16?Theme::muted:Theme::green,true,juce::Justification::centred);
    // The dock fits the unused footer without shrinking the eight-row viewport.
    // Cable spine terminates in the real vocal-source link box; rack-side
    // scrolling and left/right docking retain the same local geometry.
    if(links>0) {
        g.setColour(Theme::green.withAlpha(.57f));
        int firstLinked=-1;
        for(int v=0;v<visibleRows && scrollOffset+v<active;++v)
            if(sidechainLinked(mainSlotIdAt(scrollOffset+v))){
                firstLinked=rowStart+rowStep*v+37;break;
            }
        if(firstLinked>=0) {
            g.drawLine(5.f,(float)firstLinked,5.f,(float)dockTop+13.f,1.25f);
            g.drawLine(5.f,(float)dockTop+13.f,10.f,(float)dockTop+13.f,1.25f);
        }
    }
    const auto dock=juce::Rectangle<float>(10.f,(float)dockTop,196.f,45.f);
    g.setColour(Theme::panelAlt);g.fillRoundedRectangle(dock,5.f);
    g.setColour(Theme::stroke.withAlpha(.7f));
    g.drawRoundedRectangle(dock,5.f,.85f);
    int sends=0;for(int lane=1;lane<=SkellPresetAudioProcessor::auxRackCount;++lane)if(processor.auxRackEnabled(lane))++sends;
    Theme::text(g,(links||sends)?"SIDECHAIN":"ADD SIDECHAIN",{18,dockTop+3,116,17},11.f,Theme::white,true);
    const auto linkButton=juce::Rectangle<float>(137.f,(float)dockTop+3.f,62.f,19.f);
    g.setColour(Theme::panelAlt.interpolatedWith(Theme::muted,.17f));g.fillRoundedRectangle(linkButton,4.f);
    g.setColour(Theme::stroke.brighter(.35f));g.drawRoundedRectangle(linkButton.reduced(.4f),4.f,.8f);
    Theme::text(g,(links||sends)?"EDIT  >":"ADD  >",{137,dockTop+3,62,19},10.5f,
        Theme::white.interpolatedWith(Theme::green,.30f),true,juce::Justification::centred);
    Theme::fittedText(g,sends?juce::String(sends)+(sends==1?" SEND RACK":" SEND RACKS"):juce::String(links)+(links==1?" LINKED EFFECT":" LINKED EFFECTS"),{18,dockTop+23,181,18},10.f,(links||sends)?Theme::green:Theme::muted,true);
    // Reordering remains available through gestures and the context menu.
    // The visible FX movement/status strip is intentionally removed.
    if(contextOpen&&(!contextOverlay||!contextOverlay->isVisible()))paintContextMenu(g);
}
void ChainPanel::paintContextMenu(juce::Graphics& g) {
        const auto bounds=juce::Rectangle<float>(7.f,(float)contextTop,(float)contextWidth,(float)contextHeight);
        g.setColour(Theme::bg.withAlpha(.98f));g.fillRoundedRectangle(bounds,8.f);
        Theme::panelBox(g,bounds,8.f,true);
        const auto effectName=processor.slotType(contextSlot)==
            SkellPresetAudioProcessor::ExternalVST3
            ?processor.hostedVST3Name(contextSlot)
            :processor.moduleDisplayName(processor.slotType(contextSlot));
        Theme::fittedText(g,effectName.isEmpty()?"RACK ACTIONS":effectName,
                          {17,contextTop+3,contextWidth-20,19},11,Theme::green,true);
        const juce::StringArray choices{
            "EDIT EFFECT","REPLACE EFFECT","MOVE UP","MOVE DOWN",
            "BYPASS / ENABLE","CLEAR EFFECT","REMOVE FROM RACK",sidechainLinked(contextSlot)?"REMOVE SIDECHAIN":"ADD SIDECHAIN","LOAD DAW PLUGIN..."};
        for(int row=0;row<(int)contextOrder.size();++row) {
            const int i=contextOrder[(size_t)row];
            const int y=contextTop+contextHeader+row*contextStep;
            const bool enabled=contextActionEnabled(i);
            const auto accent=(i==5||i==6)?Theme::red:Theme::green;
            g.setColour(i==contextHover&&enabled?accent.withAlpha(.19f):
                        (i%2?Theme::plot.withAlpha(.55f):Theme::panelAlt.withAlpha(.65f)));
            g.fillRoundedRectangle(13.f,(float)y,(float)(contextWidth-12),(float)contextRowHeight,3.f);
            g.setColour((i==contextHover&&enabled)?accent:
                        (enabled?((i==5||i==6)?Theme::red:Theme::white):Theme::muted.withAlpha(.35f)));
            g.setFont(Theme::font(11.f,true));
            g.drawFittedText(choices[i],{20,y+1,contextWidth-25,contextRowHeight-2},
                             juce::Justification::centredLeft,1,.82f);
        }
 }

void ChainPanel::refreshIfChanged() {
    const int currentSlots=mainSlotCount();
    int enabledSends=0;for(int lane=1;lane<=SkellPresetAudioProcessor::auxRackCount;++lane)if(processor.auxRackEnabled(lane))enabledSends|=1<<lane;
    bool changed=!visualSnapshotValid || currentSlots!=lastSlotCount || enabledSends!=lastSends;
    lastSends=enabledSends;
    lastSlotCount=currentSlots;
    clampScroll();
    if(contextOpen && contextPosition()<0){
        dismissContext();changed=true;
    }
    if(wetDragSlot>=0 && processor.slotType(wetDragSlot)==SkellPresetAudioProcessor::Empty){
        finishWetGesture();changed=true;
    }
    for(int row=0;row<currentSlots;++row) {
        const int slot=mainSlotIdAt(row);
        const auto prefix="s"+juce::String(slot+1)+"_";
        const auto* enabled=processor.state.getRawParameterValue(prefix+"on");
        const int wetPercent=juce::jlimit(0,100,juce::roundToInt(slotWet(slot)*100.f));
        // The previous 65536 stride collided when module IDs exceeded 15.
        // Use disjoint fields for physical ID, 45 types, on/off and wet.
        const int value=(slot<<20)|(processor.slotType(slot)<<12)|
            (enabled && enabled->load()>.5f?2048:0)|(wetPercent<<4)|(sidechainLinked(slot)?1:0); // no 30-Hz per-row peak-driven repaints
        if(value!=lastVisual[(size_t)row])changed=true;
        lastVisual[(size_t)row]=value;
    }
    visualSnapshotValid=true;
    if(changed){repaint();if(contextOverlay&&contextOpen)contextOverlay->repaint();}
}
int ChainPanel::contextPosition() const noexcept {
    if(contextSlot<0)return -1;
    for(int row=0;row<mainSlotCount();++row)
        if(mainSlotIdAt(row)==contextSlot)return row;
    return -1;
}
int ChainPanel::contextActionAt(int x,int y,int top) noexcept {
    const int relative=y-top-contextHeader;
    return x>=13 && x<7+contextWidth-6 && relative>=0 && relative<(int)contextOrder.size()*contextStep &&
           relative%contextStep<contextRowHeight?contextOrder[(size_t)(relative/contextStep)]:-1;
}
bool ChainPanel::contextActionEnabled(int index) const noexcept {
    const int pos=contextPosition();
    if(index<0 || index>8 || pos<0)return false;
    if(index==7)return sidechainParameter(contextSlot)!=nullptr;
    const bool nonEmpty=processor.slotType(contextSlot)!=SkellPresetAudioProcessor::Empty;
    if(index==2)return pos>0 && nonEmpty;
    if(index==3)return pos+1<mainSlotCount() && nonEmpty;
    if(index==4 || index==5)return nonEmpty;
    return true;
}
void ChainPanel::popupFor(int physicalSlot,juce::Point<int> screenPoint) {
    (void)screenPoint;
    if(physicalSlot<0 || physicalSlot>=SkellPresetAudioProcessor::slotCount)return;
    contextSlot=physicalSlot;
    const int position=contextPosition();
    if(position<0)return;
    // Theme-native right click overlay: no stock OS / DAW popup and no
    // focus-loss surprises while automating another control.
    contextTop=juce::jlimit(44,juce::jmax(44,getHeight()-contextHeight-4),
                           rowStart+(position-scrollOffset)*rowStep);
    cancelPointerGestures();
    contextHover=-1;
    contextOpen=true;
    if(auto* parent=getParentComponent()){
        if(!contextOverlay)contextOverlay=std::make_unique<ContextOverlay>(*this);
        if(contextOverlay->getParentComponent()!=parent)parent->addChildComponent(*contextOverlay);
        const auto area=parent->getLocalBounds();
        const int x=getRight()+8+contextWidth<=area.getRight()?getRight()+8:
            juce::jmax(area.getX(),getX()-contextWidth-8);
        const int y=juce::jlimit(area.getY(),juce::jmax(area.getY(),area.getBottom()-contextHeight),getY()+contextTop);
        contextOverlay->menu={x,y,contextWidth,contextHeight};
        contextOverlay->setBounds(area);contextOverlay->setVisible(true);contextOverlay->toFront(false);
        contextOverlay->repaint();
    }
    if(isShowing())grabKeyboardFocus();
    repaint();
}
void ChainPanel::selectContextAction(int index) {
    if(!contextOpen || !contextActionEnabled(index))return;
    const int physical=contextSlot,position=contextPosition();
    dismissContext();
    if(position<0)return;
    if(index==2 && position>0)movePhysicalSlot(physical,position-1);
    if(index==3 && position+1<mainSlotCount())
        movePhysicalSlot(physical,position+1);
    if(index==4)toggleSlotPower(physical);
    if(index==5) {
        if(onBeforeRemove)onBeforeRemove();
        processor.setSlotOn(physical,false);
        processor.setSlotType(physical,SkellPresetAudioProcessor::Empty);
        if(onAfterRemove)onAfterRemove();
    }
    if(index==6){removeEffectAt(position);return;}
    if(index==7){if(onBeforeRemove)onBeforeRemove();toggleSidechainLink(physical);if(onAfterRemove)onAfterRemove();return;}
    selected=physical;
    if(onSelection)onSelection(physical);
    if(index==1 && onReplaceRequest)onReplaceRequest(physical);
    if(index==8 && onDawPluginRequest)onDawPluginRequest(physical);
    visualSnapshotValid=false;
    repaint();
}
void ChainPanel::removeEffectAt(int position) {
    if(position<0 || position>=mainSlotCount())return;
    const int physical=mainSlotIdAt(position);
    if(processor.slotType(physical)==SkellPresetAudioProcessor::Empty)return;
    if(onBeforeRemove)onBeforeRemove();
    cancelPointerGestures();
    if(processor.activeSlotCount()<=SkellPresetAudioProcessor::defaultSlotCount) {
        processor.setSlotOn(physical,false);
        processor.setSlotType(physical,SkellPresetAudioProcessor::Empty);
        processor.reorderSlot(physicalPosition(position),processor.activeSlotCount()-1);
    } else processor.removeRackSlot(physicalPosition(position));
    selected=-1;clampScroll();visualSnapshotValid=false;
    if(onAfterRemove)onAfterRemove();
    if(onClearSelection)onClearSelection();
    repaint();
}
void ChainPanel::addModule() {
    // A new slot is real: a preallocated DSP engine plus stable s11..s16
    // automation parameters. The UI scrolls to reveal it.
    if(onBeforeRemove)onBeforeRemove();
    const int slot=processor.appendRackSlot();
    if(onAfterRemove)onAfterRemove();
    if(slot<0)return;
    scrollOffset=juce::jmax(0,mainSlotCount()-visibleRows);
    selected=slot;
    if(onSelection)onSelection(slot);
    // The plus button must open the searchable, movable library directly,
    // not the new right-click action menu for an empty slot.
    if(onReplaceRequest)onReplaceRequest(slot);
    repaint();
}
bool ChainPanel::testSafeRemovalTarget() {
    if(mainSlotCount()<1)return false;
    const int id=mainSlotIdAt(0),type=processor.slotType(id),count=processor.activeSlotCount();
    if(type==SkellPresetAudioProcessor::Empty)return false;
    const int priorScroll=scrollOffset,priorSelected=selected;
    scrollOffset=0;
    dismissContext();
    const juce::Point<float> point(39.f,(float)rowStart+34.f);
    const auto now=juce::Time::getCurrentTime();
    const auto source=juce::Desktop::getInstance().getMainMouseSource();
    const auto event=[&](bool down){return juce::MouseEvent(source,point,
        juce::ModifierKeys(down?juce::ModifierKeys::leftButtonModifier:0),
        1.f,0.f,0.f,0.f,0.f,this,this,now,point,now,1,false);};
    mouseDown(event(true));mouseUp(event(false));
    const bool safe=processor.activeSlotCount()==count && mainSlotIdAt(0)==id && processor.slotType(id)==type;
    // Test the existing removal action on the disposable fixture only.
    popupFor(id,{});
    const bool menu=contextOpen && contextActionEnabled(6);
    dismissContext();
    scrollOffset=priorScroll;selected=priorSelected;visualSnapshotValid=false;repaint();
    return safe && menu;
}
void ChainPanel::mouseDown(const juce::MouseEvent& e) {
    if(contextOpen) {
        if(!e.mods.isLeftButtonDown() || e.mods.isPopupMenu())return;
        const int line=contextActionAt(e.x,e.y,contextTop);
        if(line>=0)selectContextAction(line);
        else {dismissContext();repaint();}
        return;
    }
    if(!e.mods.isLeftButtonDown() && !e.mods.isPopupMenu())return;
    if(e.x>=10 && e.x<=206 && e.y>=dockTop && e.y<dockTop+45) {
        if(e.mods.isPopupMenu() || e.getNumberOfClicks()!=1)return;
        openSidechainTargets();return;
    }
    // Rail clicks/drag move only the viewport; no audio order changes.
    if(!e.mods.isPopupMenu() && mainSlotCount()>visibleRows &&
       e.x>=205 && e.x<getWidth() &&
       e.y>=rowStart && e.y<rowStart+visibleRows*rowStep-4) {
        const float railTop=(float)rowStart;
        const float railHeight=(float)(visibleRows*rowStep-4);
        const float thumbHeight=railHeight*(float)visibleRows/
            (float)mainSlotCount();
        const float thumbY=railTop+
            (railHeight-thumbHeight)*(float)scrollOffset/
            (float)(mainSlotCount()-visibleRows);
        railGrabOffset=(float)e.y>=thumbY && (float)e.y<=thumbY+thumbHeight
            ?(float)e.y-thumbY:thumbHeight*.5f;
        railDragging=true;railHovered=true;
        moveNotice={};
        grabKeyboardFocus();
        moveRailTo(e.y);return;
    }
    if(e.x>=174 && e.x<=208 && e.y>=5 && e.y<43) {
        if(!e.mods.isPopupMenu() && onMicRequest)onMicRequest();
        return;
    }
    if(!e.mods.isPopupMenu() && e.x>=8 && e.x<=132 && e.y>=5 && e.y<43) {
        dockingDrag=true;
        dockCandidateRight=dockedRight;
        setMouseCursor(juce::MouseCursor::DraggingHandCursor);
        repaint();
        return;
    }
    if(e.x>=10 && e.x<=206 && e.y>=addTop && e.y<addTop+addHeight) {
        if(!e.mods.isPopupMenu())
            addModule();
        return;
    }
    const int index=rowAt(e.y);
    if(index<0 || e.x<10 || e.x>206) {
        // Dead rack space is for scrolling/dragging the rack, not a hidden
        // return-to-home shortcut. Only a deliberate blank gap or the
        // VISUAL control should leave the current effect editor.
        return;
    }
    const auto slot=mainSlotIdAt(index);
    if(e.mods.isPopupMenu()){popupFor(slot,e.getScreenPosition());return;}
    if(e.x>=powerControlLeft && e.x<powerControlRight) {
        if(e.getNumberOfClicks()==1) {
            if(processor.slotType(slot)==SkellPresetAudioProcessor::Empty) {
                selected=slot;
                if(onSelection)onSelection(slot);
                if(onReplaceRequest)onReplaceRequest(slot);
                repaint();
            } else toggleSlotPower(slot);
        }
        return;
    }
    if(e.x>=wetControlLeft && e.x<=wetControlRight) {
        if(processor.slotType(slot)==SkellPresetAudioProcessor::Empty)return;
        selected=slot;
        if(onSelection)onSelection(slot);
        finishWetGesture();
        wetDragSlot=slot;hoveredWetSlot=slot;
        wetDragStart=slotWet(slot);pressPoint=e.getPosition();repaint();
        if(auto* p=processor.state.getParameter("s"+juce::String(slot+1)+"_wet"))
            p->beginChangeGesture();
        return;
    }
    selected=slot;if(onSelection)onSelection(slot);
    grabKeyboardFocus();
    pendingFrom=index;pendingPhysical=slot;
    dragFrom=dragTo=-1;dragging=false;pressPoint=e.getPosition();repaint();
}
void ChainPanel::mouseDrag(const juce::MouseEvent& e) {
    if(railDragging) {moveRailTo(e.y);return;}
    if(wetDragSlot>=0) {
        const float delta=(float)(pressPoint.y-e.y)*.008f
                        +(float)(e.x-pressPoint.x)*.003f;
        setSlotWet(wetDragSlot,wetDragStart+delta);
        return;
    }
    if(dockingDrag) {
        if(auto* parent=getParentComponent()) {
            const int parentX=e.getEventRelativeTo(parent).getPosition().x;
            dockCandidateRight=parentX>=parent->getWidth()/2;
            repaint();
        }
        return;
    }
    if(pendingFrom<0 || pendingPhysical<0)return;
    if(!dragging && e.getPosition().getDistanceFrom(pressPoint)>6) {
        dragging=true;dragFrom=pendingFrom;dragTo=pendingFrom;
    }
    if(dragging) {
        dragTo=juce::jlimit(0,mainSlotCount()-1,scrollOffset+(e.y-rowStart)/rowStep);
        repaint();
    }
}
void ChainPanel::mouseUp(const juce::MouseEvent& e) {
    if(railDragging){
        railDragging=false;
        railHovered=e.x>=205 && e.x<getWidth();repaint();return;
    }
    if(wetDragSlot>=0) {
        finishWetGesture();
        const int hoverRow=(e.x>=wetControlLeft && e.x<=wetControlRight)?
            rowAt(e.y):-1;
        hoveredWetSlot=hoverRow>=0?mainSlotIdAt(hoverRow):-1;
        repaint();return;
    }
    if(dockingDrag) {
        dockingDrag=false;
        setMouseCursor(juce::MouseCursor::NormalCursor);
        if(onDockRequest)onDockRequest(dockCandidateRight);
        repaint();
        return;
    }
    if(pendingFrom<0)return;
    if(dragging && dragTo>=0 && pendingPhysical>=0)
        movePhysicalSlot(pendingPhysical,dragTo);
    pendingFrom=dragFrom=dragTo=pendingPhysical=-1;dragging=false;repaint();
}

void ChainPanel::mouseDoubleClick(const juce::MouseEvent& e) {
    if(e.mods.isPopupMenu() || !e.mods.isLeftButtonDown() || contextOpen)return;
    const int row=rowAt(e.y);
    if(row<0 || e.x<10 || e.x>powerControlRight)return;
    const int slot=mainSlotIdAt(row);
    if(e.x>=powerControlLeft)return; // power is a single-click switch
    if(e.x>=wetControlLeft) {
        if(processor.slotType(slot)==SkellPresetAudioProcessor::Empty)return;
        finishWetGesture();
        if(auto* p=processor.state.getParameter("s"+juce::String(slot+1)+"_wet")){
            p->beginChangeGesture();
            setSlotWet(slot,1.f);
            p->endChangeGesture();
        }
        return; // FL-style double-click resets wet
    }
    selectAndReplace(row);
}
void ChainPanel::mouseMove(const juce::MouseEvent& e) {
    const bool nextRail=mainSlotCount()>visibleRows &&
        e.x>=205 && e.x<getWidth() &&
        e.y>=rowStart && e.y<rowStart+visibleRows*rowStep-4;
    if(railHovered!=nextRail){railHovered=nextRail;repaint();}
    if(nextRail && !contextOpen){
        setTooltip("Rack scrollbar: wheel to scroll, click track to jump, drag thumb to navigate. Effect order stays unchanged.");
        setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
        return;
    }
    if(contextOpen) {
        const int target=contextActionAt(e.x,e.y,contextTop);
        const int hovered=contextActionEnabled(target)?target:-1;
        if(hovered!=contextHover){contextHover=hovered;repaint();}
        setMouseCursor(hovered>=0?juce::MouseCursor::PointingHandCursor:
                                juce::MouseCursor::NormalCursor);
        return;
    }
    if(e.x>=10 && e.x<=206 && e.y>=dockTop && e.y<dockTop+45) {
        setTooltip("Add sidechain: choose the effect you want your vocal to duck.");
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        return;
    }
    const int next=(e.x>=10 && e.x<=206)?rowAt(e.y):-1;
    const int hoveredPhysical=next>=0?mainSlotIdAt(next):-1;
    if(wheelTargetSlot>=0 &&
       (std::abs(e.x-lastWheelX)>12 || std::abs(e.y-lastWheelY)>10)) {
        wheelTargetSlot=-1;
        effectWheelCarry=0.f;
    } // pointer movement, not a reordered row, ends the wheel latch
    const int nextWet=(hoveredPhysical>=0 &&
                       processor.slotType(hoveredPhysical)!=SkellPresetAudioProcessor::Empty &&
                       e.x>=wetControlLeft && e.x<=wetControlRight)?hoveredPhysical:-1;
    if(next!=hoveredRow || nextWet!=hoveredWetSlot) {
        hoveredRow=next;hoveredWetSlot=nextWet;repaint();
    }
    const bool add=(e.y>=addTop && e.y<addTop+addHeight && e.x>=10 && e.x<=206);
    if(e.y>=5 && e.y<43 && e.x>=174 && e.x<=208) {
        setTooltip("Open movable microphone modeling widget");
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    } else if(e.y>=5 && e.y<43 && e.x>=8 && e.x<=132)
        setMouseCursor(juce::MouseCursor::DraggingHandCursor);
    else if(next>=0 && e.x>=wetControlLeft && e.x<wetControlRight) {
        const int physical=mainSlotIdAt(next);
        if(processor.slotType(physical)==SkellPresetAudioProcessor::Empty) {
            setTooltip("Empty rack slot: double-click its name to add an effect");
            setMouseCursor(juce::MouseCursor::NormalCursor);
            return;
        }
        setTooltip("WET "+juce::String(juce::roundToInt(slotWet(physical)*100.f))+
                   "%  /  drag to blend  /  double-click to reset");
        setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
    } else if(next>=0 && e.x>=powerControlLeft) {
        setTooltip("Click green dot to enable / bypass this effect");
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    } else if(next>=0) {
        const int physical=mainSlotIdAt(next);
        const auto fullName=processor.slotType(physical)==SkellPresetAudioProcessor::ExternalVST3
            ?processor.hostedVST3Name(physical):processor.moduleDisplayName(processor.slotType(physical));
        setTooltip((fullName.isNotEmpty()?fullName+" / ":"")+
            "Click to edit / drag: reorder / right-click: actions / Shift+wheel: scroll");
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    } else if(add)setMouseCursor(juce::MouseCursor::PointingHandCursor);
    else setMouseCursor(juce::MouseCursor::NormalCursor);
}
void ChainPanel::mouseExit(const juce::MouseEvent&) {
    hoveredRow=-1;hoveredWetSlot=-1;railHovered=false;wheelTargetSlot=-1;
    setMouseCursor(juce::MouseCursor::NormalCursor);
    repaint();
}

// Move the chosen PHYSICAL slot ID, never rename/rewrite its APVTS values.
bool ChainPanel::movePhysicalSlot(int physical,int destination){
    if(physical<0 || physical>=SkellPresetAudioProcessor::slotCount ||
       processor.slotType(physical)==SkellPresetAudioProcessor::Empty)return false;
    int from=-1;
    for(int i=0;i<mainSlotCount();++i)
        if(mainSlotIdAt(i)==physical){from=i;break;}
    if(from<0 || destination<0 || destination>=mainSlotCount() ||
       from==destination)return false;
    if(onBeforeRemove)onBeforeRemove();
    processor.reorderSlot(physicalPosition(from),physicalPosition(destination));
    if(onAfterRemove)onAfterRemove();
    selectPhysical(physical);
    moveNotice=juce::String("FX ")+juce::String(from+1)+"  "+
        (destination<from?"UP":"DOWN")+"  "+juce::String(destination+1);
    visualSnapshotValid=false;
    repaint();
    return true;
}
void ChainPanel::selectPhysical(int physical){
    int position=-1;
    for(int i=0;i<mainSlotCount();++i)
        if(mainSlotIdAt(i)==physical){position=i;break;}
    if(position<0)return;
    // Keep the moved/keyboard-selected effect in the visible eight-row view.
    if(position<scrollOffset)scrollOffset=position;
    if(position>=scrollOffset+visibleRows)
        scrollOffset=position-visibleRows+1;
    clampScroll();
    selected=physical;
    if(onSelection)onSelection(physical);
    hoveredWetSlot=-1;
    visualSnapshotValid=false;
    repaint();
}
void ChainPanel::moveRailTo(int y){
    const int count=mainSlotCount();
    if(count<=visibleRows)return;
    const float height=(float)(visibleRows*rowStep-4);
    const float thumbHeight=height*(float)visibleRows/(float)count;
    const float travel=height-thumbHeight;
    if(travel<=0.f)return;
    const float position=((float)y-(float)rowStart-railGrabOffset)/travel;
    const int next=juce::jlimit(0,count-visibleRows,
        juce::roundToInt(position*(float)(count-visibleRows)));
    if(scrollOffset!=next){
        scrollOffset=next;hoveredRow=-1;hoveredWetSlot=-1;
        visualSnapshotValid=false;
        repaint();
    }
}
// 0 = scroll viewport, 1 = reorder FX, 2 = automate wet.
// Track/side/power/gutter = scroll; center body = reorder; wet knob = wet.
int ChainPanel::wheelRegionAt(int x,int y,bool shift) const{
    if(shift)return 0;
    const int row=rowAt(y);
    if(row<0)return 0;
    if(x>=wetControlLeft && x<=wetControlRight)return 2;
    // Effect name/grip: reorder. Wet control: trim. Power/gutter/Shift: scroll.
    return x>=10&&x<wetControlLeft&&processor.slotType(mainSlotIdAt(row))!=SkellPresetAudioProcessor::Empty?1:0;
}
void ChainPanel::applyEffectWheel(int physical,float deltaY){
    if(!std::isfinite(deltaY) || deltaY==0.f)return;
    const double now=juce::Time::getMillisecondCounterHiRes();
    // Latch the PHYSICAL effect throughout a single trackpad/wheel gesture.
    // Otherwise moving the face out from under the cursor accidentally
    // starts moving its replacement row in the opposite direction.
    if(wheelTargetSlot!=physical || now-lastWheelEventMs>360.){
        wheelTargetSlot=physical;effectWheelCarry=0.f;
    }
    lastWheelEventMs=now;
    if(effectWheelCarry*deltaY<0.f)effectWheelCarry=0.f;
    effectWheelCarry=juce::jlimit(-1.f,1.f,effectWheelCarry+deltaY);
    // Half a conventional mouse-wheel step is enough, but tiny trackpad
    // deltas must accumulate instead of unintentionally shuffling the rack.
    if(std::abs(effectWheelCarry)<.45f)return;
    effectWheelCarry=0.f;
    int position=-1;
    for(int i=0;i<mainSlotCount();++i)
        if(mainSlotIdAt(i)==physical){position=i;break;}
    if(position<0)return;
    const int next=position+(deltaY<0.f?1:-1);
    movePhysicalSlot(physical,next);
}
bool ChainPanel::keyPressed(const juce::KeyPress& key){
    if(key.getKeyCode()==juce::KeyPress::escapeKey){
        if(contextOpen){
            dismissContext();repaint();return true;
        }
        return false;
    }
    if(contextOpen){
        const int code=key.getKeyCode();
        if(code==juce::KeyPress::upKey||code==juce::KeyPress::downKey||
           code==juce::KeyPress::homeKey||code==juce::KeyPress::endKey){
            const int delta=code==juce::KeyPress::upKey||code==juce::KeyPress::endKey?-1:1;
            const auto found=std::find(contextOrder.begin(),contextOrder.end(),contextHover);
            const int current=found==contextOrder.end()?-1:(int)(found-contextOrder.begin());
            int next=code==juce::KeyPress::homeKey?0:code==juce::KeyPress::endKey?8:
                current<0?(delta>0?0:8):juce::jlimit(0,8,current+delta);
            while(next>=0 && next<9 && !contextActionEnabled(contextOrder[(size_t)next]))next+=delta;
            if(next>=0 && next<9)contextHover=contextOrder[(size_t)next];
            if(contextOverlay)contextOverlay->repaint();
            repaint();return true;
        }
        if(code==juce::KeyPress::returnKey||code==juce::KeyPress::spaceKey)
            selectContextAction(contextHover>=0?contextHover:0);
        // Do not let rack reordering shortcuts pass through an open menu.
        return true;
    }
    const bool command=key.getModifiers().isCommandDown();
    const bool shift=key.getModifiers().isShiftDown();
    int position=-1;
    for(int i=0;i<mainSlotCount();++i)
        if(mainSlotIdAt(i)==selected){position=i;break;}
    if(position<0 && mainSlotCount()>0)position=0;
    if(position<0)return false;
    const int code=key.getKeyCode();
    if(code==juce::KeyPress::upKey || code==juce::KeyPress::downKey){
        const int delta=code==juce::KeyPress::upKey?-1:1;
        if(command){
            movePhysicalSlot(mainSlotIdAt(position),position+delta);
        } else if(shift){
            applyWheelDelta(delta<0?.5f:-.5f);
        } else {
            const int next=juce::jlimit(0,mainSlotCount()-1,
                position+delta);
            selectPhysical(mainSlotIdAt(next));
        }
        return true;
    }
    if(code==juce::KeyPress::homeKey || code==juce::KeyPress::endKey){
        const int target=code==juce::KeyPress::homeKey
            ?0:mainSlotCount()-1;
        if(command && shift)
            movePhysicalSlot(mainSlotIdAt(position),target);
        else if(!command)
            selectPhysical(mainSlotIdAt(target));
        return true;
    }
    if(code==juce::KeyPress::pageUpKey ||
       code==juce::KeyPress::pageDownKey){
        const int delta=code==juce::KeyPress::pageUpKey
            ?-(visibleRows-1):visibleRows-1;
        scrollOffset=juce::jlimit(0,
            juce::jmax(0,mainSlotCount()-visibleRows),
            scrollOffset+delta);
        moveNotice={};hoveredRow=-1;visualSnapshotValid=false;repaint();
        return true;
    }
    if((code==juce::KeyPress::deleteKey || code==juce::KeyPress::backspaceKey) && selected>=0){removeEffectAt(position);return true;}
    if(code==juce::KeyPress::returnKey){
        selectPhysical(mainSlotIdAt(position));
        return true;
    }
    if(command && (code=='R' || code=='r')){
        selectAndReplace(position);return true;
    }
    if(command && (code=='B' || code=='b')){
        toggleSlotPower(mainSlotIdAt(position));return true;
    }
    if(command && code=='0'){
        const int physical=mainSlotIdAt(position);
        const auto name="s"+juce::String(physical+1)+"_wet";
        if(processor.slotType(physical)!=SkellPresetAudioProcessor::Empty)
            if(auto* parameter=processor.state.getParameter(name)){
                parameter->beginChangeGesture();
                setSlotWet(physical,1.f);
                parameter->endChangeGesture();
            }
        return true;
    }
    return false;
}
void ChainPanel::applyWheelDelta(float deltaY) {
    if(!std::isfinite(deltaY) || deltaY==0.f)return;
    if(railWheelCarry*deltaY<0.f)railWheelCarry=0.f;
    railWheelCarry=juce::jlimit(-1.f,1.f,railWheelCarry+deltaY);
    // Trackpad micro-deltas are not separate commands; one row per detent.
    if(std::abs(railWheelCarry)<.12f)return;
    const int direction=railWheelCarry<0.f?1:-1;
    railWheelCarry=0.f;
    const int next=juce::jlimit(0,
        juce::jmax(0,mainSlotCount()-visibleRows),scrollOffset+direction);
    if(next!=scrollOffset){scrollOffset=next;hoveredRow=-1;hoveredWetSlot=-1;
        moveNotice={};
        visualSnapshotValid=false;repaint();}
}
void ChainPanel::applyWetWheel(int physical,float deltaY) {
    if(physical<0 || physical>=SkellPresetAudioProcessor::slotCount ||
       processor.slotType(physical)==SkellPresetAudioProcessor::Empty ||
       !std::isfinite(deltaY) || deltaY==0.f)return;
    auto* p=processor.state.getParameter("s"+
        juce::String(physical+1)+"_wet");
    if(!p)return;
    // Smooth trackpads produce tiny deltas; old fixed 2.5%/event jumps
    // were overly sensitive. Cap each gesture to 5% and preserve the
    // physical slot ID even after rack reordering.
    const float delta=juce::jlimit(-.05f,.05f,deltaY*.09f);
    p->beginChangeGesture();
    setSlotWet(physical,slotWet(physical)+delta);
    p->endChangeGesture();
    hoveredWetSlot=physical;repaint();
}
void ChainPanel::mouseWheelMove(const juce::MouseEvent& event,
                                const juce::MouseWheelDetails& wheel) {
    if(contextOpen){dismissContext();repaint();}
    if(wetDragSlot>=0 || dragging || dockingDrag || railDragging)return;
    const int region=wheelRegionAt(event.x,event.y,event.mods.isShiftDown());
    const int row=rowAt(event.y);
    if(region==2 && row>=0){
        wheelTargetSlot=-1;
        applyWetWheel(mainSlotIdAt(row),wheel.deltaY);
        return;
    }
    if(region==1 && row>=0){
        if(wheel.isInertial)return; // momentum must never reorder another effect
        // Hold the moving effect by its permanent ID until the trackpad
        // gesture ends, despite the next row appearing under the pointer.
        const double now=juce::Time::getMillisecondCounterHiRes();
        const bool samePointer=std::abs(event.x-lastWheelX)<=12 &&
                               std::abs(event.y-lastWheelY)<=10;
        const int physical=wheelTargetSlot>=0 &&
            now-lastWheelEventMs<360. && samePointer
            ?wheelTargetSlot:mainSlotIdAt(row);
        lastWheelX=event.x;lastWheelY=event.y;
        applyEffectWheel(physical,wheel.deltaY);
        return;
    }
    wheelTargetSlot=-1;effectWheelCarry=0.f;
    moveNotice={};
    applyWheelDelta(wheel.deltaY);
}
bool ChainPanel::testWheelRegions(){
    // The three controls must remain independent at the first rack row.
    const int y=rowStart+rowHeight/2;
    return wheelRegionAt(100,y,false)==(processor.slotType(mainSlotIdAt(rowAt(y)))==SkellPresetAudioProcessor::Empty?0:1) &&
           wheelRegionAt(165,y,false)==2 &&
           wheelRegionAt(193,y,false)==0 &&
           wheelRegionAt(209,y,false)==0 &&
           wheelRegionAt(100,y,true)==0 &&
           wheelRegionAt(165,y,true)==0 &&
           wheelRegionAt(100,5,false)==0 &&
           contextActionAt(13,50+contextHeader,50)==0 &&
           contextActionAt(contextWidth,50+contextHeader+contextRowHeight-1,50)==0 &&
           contextActionAt(contextWidth,50+contextHeader+contextRowHeight,50)==-1 &&
           contextActionAt(contextWidth+1,50+contextHeader,50)==-1 &&
           contextActionAt(13,50+contextHeader+6*contextStep+contextRowHeight-1,50)==5 &&
           contextActionAt(13,50+contextHeader+6*contextStep+contextRowHeight,50)==-1 &&
           contextActionAt(13,50+contextHeader+7*contextStep+contextRowHeight-1,50)==6 &&
           contextActionAt(13,50+contextHeader+7*contextStep+contextRowHeight,50)==-1;
}
bool ChainPanel::testProgrammaticSelectionReveal(){
    if(mainSlotCount()<=visibleRows)return false;
    const int oldSelection=selected,oldScroll=scrollOffset;
    const int last=mainSlotCount()-1;
    const int target=mainSlotIdAt(last);
    scrollOffset=0;
    setSelectedSlot(target);
    const bool revealed=selected==target &&
        last>=scrollOffset && last<scrollOffset+visibleRows;
    scrollOffset=oldScroll;selected=oldSelection;
    visualSnapshotValid=false;repaint();
    return revealed;
}
bool ChainPanel::testRackRailNavigation(){
    const int count=mainSlotCount();
    if(count<=visibleRows)return false;
    const int previousScroll=scrollOffset;
    const float previousGrab=railGrabOffset;
    std::array<int,SkellPresetAudioProcessor::slotCount> order{};
    for(int i=0;i<count;++i)order[(size_t)i]=mainSlotIdAt(i);
    // Exercise the actual mouse handlers, not just the geometry helper.
    // Grab the middle of the thumb, drag to both extremes, and release.
    dismissContext();scrollOffset=0;railGrabOffset=0.f;
    const float height=(float)(visibleRows*rowStep-4);
    const float thumb=height*(float)visibleRows/(float)count;
    const juce::Point<float> down((float)getWidth()-2.f,(float)rowStart+thumb*.5f);
    const auto now=juce::Time::getCurrentTime();
    const auto source=juce::Desktop::getInstance().getMainMouseSource();
    const auto event=[&](juce::Point<float> point,bool pressed,bool moved){
        return juce::MouseEvent(source,point,juce::ModifierKeys(pressed?juce::ModifierKeys::leftButtonModifier:0),
            1.f,0.f,0.f,0.f,0.f,this,this,now,down,now,1,moved);
    };
    mouseDown(event(down,true,false));
    const bool grabbed=railDragging && scrollOffset==0;
    const juce::Point<float> bottom(down.x,(float)rowStart+height-1.f);
    mouseDrag(event(bottom,true,true));
    const bool atBottom=scrollOffset==count-visibleRows;
    mouseDrag(event(down,true,true));
    const bool atTop=scrollOffset==0;
    mouseUp(event(down,false,true));
    bool valid=grabbed && atBottom && atTop && !railDragging;
    for(int i=0;i<count;++i)
        valid=valid && mainSlotIdAt(i)==order[(size_t)i];
    scrollOffset=previousScroll;railGrabOffset=previousGrab;
    visualSnapshotValid=false;repaint();
    return valid;
}
bool ChainPanel::testWheelReordersPhysicalEffect(){
    const int count=mainSlotCount();
    if(count<3)return false;
    const int first=mainSlotIdAt(0),second=mainSlotIdAt(1);
    if(processor.slotType(first)==SkellPresetAudioProcessor::Empty)return false;
    std::array<int,SkellPresetAudioProcessor::slotCount> before{};
    for(int i=0;i<count;++i)before[(size_t)i]=mainSlotIdAt(i);
    const int oldSelected=selected,oldScroll=scrollOffset;
    const auto previousNotice=moveNotice;
    const float priorWet=slotWet(first);
    wheelTargetSlot=-1;effectWheelCarry=0.f;lastWheelEventMs=0.;
    applyEffectWheel(first,-.5f);
    const bool down=mainSlotIdAt(1)==first &&
        mainSlotIdAt(0)==second;
    applyEffectWheel(first,-.5f); // same physical ID, not the replacement row
    const bool downTwice=mainSlotIdAt(2)==first;
    applyEffectWheel(first,.5f);
    applyEffectWheel(first,.5f);
    bool restored=true;
    for(int i=0;i<count;++i)
        restored=restored && mainSlotIdAt(i)==before[(size_t)i];
    if(!restored){
        int position=-1;
        for(int i=0;i<count;++i)
            if(mainSlotIdAt(i)==first)position=i;
        if(position>=0)processor.reorderSlot(physicalPosition(position),physicalPosition(0));
    }
    bool finalOrder=true;
    for(int i=0;i<count;++i)
        finalOrder=finalOrder && mainSlotIdAt(i)==before[(size_t)i];
    selected=oldSelected;scrollOffset=oldScroll;clampScroll();
    moveNotice=previousNotice;
    wheelTargetSlot=-1;effectWheelCarry=0.f;lastWheelEventMs=0.;
    visualSnapshotValid=false;repaint();
    return down && downTwice && restored && finalOrder &&
           std::abs(slotWet(first)-priorWet)<.00001f;
}
bool ChainPanel::testRackKeyboardNavigation(){
    const int count=mainSlotCount();
    if(count<=visibleRows || count<2)return false;
    const int first=mainSlotIdAt(0),second=mainSlotIdAt(1);
    if(processor.slotType(first)==SkellPresetAudioProcessor::Empty)return false;
    const int oldSelected=selected,oldScroll=scrollOffset;
    const auto oldNotice=moveNotice;
    selectPhysical(first);
    const auto plain=juce::ModifierKeys();
    const auto command=juce::ModifierKeys(juce::ModifierKeys::commandModifier);
    keyPressed(juce::KeyPress(juce::KeyPress::downKey,plain,0));
    const bool arrowDown=selected==second;
    keyPressed(juce::KeyPress(juce::KeyPress::upKey,plain,0));
    const bool arrowUp=selected==first;
    keyPressed(juce::KeyPress(juce::KeyPress::downKey,command,0));
    const bool moveDown=mainSlotIdAt(1)==first;
    keyPressed(juce::KeyPress(juce::KeyPress::upKey,command,0));
    const bool moveUp=mainSlotIdAt(0)==first;
    keyPressed(juce::KeyPress(juce::KeyPress::endKey,plain,0));
    const bool end=selected==mainSlotIdAt(count-1) &&
        scrollOffset==count-visibleRows;
    keyPressed(juce::KeyPress(juce::KeyPress::homeKey,plain,0));
    const bool home=selected==first && scrollOffset==0;
    keyPressed(juce::KeyPress(juce::KeyPress::pageDownKey,plain,0));
    const bool pageDown=scrollOffset==count-visibleRows;
    keyPressed(juce::KeyPress(juce::KeyPress::pageUpKey,plain,0));
    const bool pageUp=scrollOffset==0;
    selected=oldSelected;scrollOffset=oldScroll;clampScroll();
    moveNotice=oldNotice;visualSnapshotValid=false;repaint();
    return arrowDown && arrowUp && moveDown && moveUp &&
           end && home && pageDown && pageUp &&
           mainSlotIdAt(0)==first && mainSlotIdAt(1)==second;
}
bool ChainPanel::testWheelScrollDoesNotReorder() {
    if(mainSlotCount()<=visibleRows)return false;
    const int oldScroll=scrollOffset;
    std::array<int,SkellPresetAudioProcessor::slotCount> before{};
    for(int i=0;i<mainSlotCount();++i)
        before[(size_t)i]=mainSlotIdAt(i);
    scrollOffset=0;
    railWheelCarry=0.f;
    applyWheelDelta(-.55f);
    bool valid=scrollOffset==1;
    for(int i=0;i<mainSlotCount();++i)
        valid=valid && before[(size_t)i]==mainSlotIdAt(i);
    scrollOffset=oldScroll;
    railWheelCarry=0.f;
    visualSnapshotValid=false;
    repaint();
    return valid;
}
bool ChainPanel::testWheelWetAndRack() {
    if(mainSlotCount()<=visibleRows)return false;
    const int physical=mainSlotIdAt(0);
    if(processor.slotType(physical)==SkellPresetAudioProcessor::Empty)return false;
    const float previous=slotWet(physical);
    const int previousScroll=scrollOffset;
    setSlotWet(physical,.50f);
    applyWetWheel(physical,.5f);
    const bool wetIncreased=std::abs(slotWet(physical)-.545f)<.002f;
    const int initialScroll=scrollOffset;
    applyWetWheel(physical,-.5f);
    const bool wetRestored=std::abs(slotWet(physical)-.50f)<.002f &&
                           scrollOffset==initialScroll;
    setSlotWet(physical,previous);
    scrollOffset=0;railWheelCarry=0.f;
    applyWheelDelta(-.2f);
    const bool scrolled=scrollOffset==1;
    scrollOffset=previousScroll;
    railWheelCarry=0.f;
    visualSnapshotValid=false;repaint();
    return wetIncreased && wetRestored && scrolled;
}
bool ChainPanel::testRemoveExtraSlot() {
    const int before=processor.activeSlotCount();
    if(before>=SkellPresetAudioProcessor::slotCount)return false;
    const int added=processor.appendRackSlot();
    if(added<0)return false;
    const bool removed=processor.removeRackSlot(before);
    const bool stable=processor.activeSlotCount()==before &&
        processor.slotIdAt(before)==added;
    visualSnapshotValid=false;repaint();
    return removed&&stable;
}
