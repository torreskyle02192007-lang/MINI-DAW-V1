#pragma once
#include "../Common.h"
#include "../AudioEngine.h"
#include "../AdvancedWorkflow.h"

namespace daw
{
/** Lightweight control surface for advanced arrangement/mixer workflow data. */

class GraphicalArrangementCanvas : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    GraphicalArrangementCanvas(AdvancedWorkflowState& st, AudioEngine& eng) : state(st), engine(eng)
    {
        setWantsKeyboardFocus(true);
        addAndMakeVisible(addTrack);addAndMakeVisible(addMidi);addAndMakeVisible(importButton);addAndMakeVisible(addBus);
        addAndMakeVisible(bus);addAndMakeVisible(source);addAndMakeVisible(destination);addAndMakeVisible(route);addAndMakeVisible(sidechain);
        addTrack.setButtonText("+ Track");addMidi.setButtonText("+ MIDI");importButton.setButtonText("Import Audio…");addBus.setButtonText("+ Bus");
        route.setButtonText("Route enabled");sidechain.setButtonText("Sidechain compressor");
        for(int i=0;i<12;++i){source.addItem("Insert "+juce::String(i),i+1);destination.addItem(i==0?"Master":"Insert "+juce::String(i),i+1);}
        source.setSelectedId(2);destination.setSelectedId(1);
        for(auto* sl:{&threshold,&ratio,&attack,&release,&knee,&depth}){addAndMakeVisible(*sl);sl->setSliderStyle(juce::Slider::LinearHorizontal);sl->setTextBoxStyle(juce::Slider::TextBoxRight,false,54,18);}
        threshold.setRange(-60,0,0.1);threshold.setValue(-24);ratio.setRange(1,20,0.1);ratio.setValue(4);attack.setRange(0.1,100,0.1);attack.setValue(3);release.setRange(5,2000,1);release.setValue(120);knee.setRange(0,24,0.1);knee.setValue(6);depth.setRange(0,1,0.01);depth.setValue(0.5);
        addTrack.onClick=[this]{state.addTrack();resized();repaint();};
        addMidi.onClick=[this]{state.addClip(selectedTrack,playheadBeat,16,false,0);repaint();};
        importButton.onClick=[this]{chooser=std::make_unique<juce::FileChooser>("Import audio",juce::File(),"*.wav;*.aiff;*.aif;*.flac;*.mp3;*.ogg");chooser->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,[this](const juce::FileChooser& fc){auto f=fc.getResult();if(f.existsAsFile())importAudio(f,selectedTrack,playheadBeat);});};
        addBus.onClick=[this]{MixerBus b;b.name="Bus "+juce::String(state.buses.size()+1);state.addBus(b.name);refreshBuses();};
        bus.onChange=[this]{loadBus();};source.onChange=[this]{saveBus();};destination.onChange=[this]{saveBus();};route.onClick=[this]{saveBus();};sidechain.onClick=[this]{saveBus();};
        for(auto* sl:{&threshold,&ratio,&attack,&release,&knee,&depth})sl->onValueChange=[this]{saveBus();};
        refreshBuses();
    }
    void resized() override
    {
        auto r=getLocalBounds();auto top=r.removeFromTop(30);addTrack.setBounds(top.removeFromLeft(78));addMidi.setBounds(top.removeFromLeft(82));importButton.setBounds(top.removeFromLeft(112));addBus.setBounds(top.removeFromLeft(70));
        auto routeRow=r.removeFromBottom(36);bus.setBounds(routeRow.removeFromLeft(110));source.setBounds(routeRow.removeFromLeft(110));destination.setBounds(routeRow.removeFromLeft(110));route.setBounds(routeRow.removeFromLeft(112));sidechain.setBounds(routeRow.removeFromLeft(150));
        auto comp=r.removeFromBottom(104);const int w=juce::jmax(80,comp.getWidth()/6);threshold.setBounds(comp.removeFromLeft(w).reduced(3));ratio.setBounds(comp.removeFromLeft(w).reduced(3));attack.setBounds(comp.removeFromLeft(w).reduced(3));release.setBounds(comp.removeFromLeft(w).reduced(3));knee.setBounds(comp.removeFromLeft(w).reduced(3));depth.setBounds(comp.removeFromLeft(w).reduced(3));
        canvasBounds=r;
    }
    bool isInterestedInFileDrag(const juce::StringArray& files) override
    { for (auto f:files) if (juce::File(f).hasFileExtension("wav;aiff;aif;flac;mp3;ogg")) return true; return false; }
    void filesDropped(const juce::StringArray& files,int x,int y) override
    { int tr=trackAt(y); if(tr<0)tr=selectedTrack; for(auto f:files) importAudio(juce::File(f),tr,beatAt(x)); }
    void paint(juce::Graphics& g) override
    {
        g.fillAll(juce::Colour(0xff111722)); juce::Graphics::ScopedSaveState saved(g); g.reduceClipRegion(canvasBounds); g.addTransform(juce::AffineTransform::translation((float)canvasBounds.getX(),(float)canvasBounds.getY())); const int label=126; const float rowH=58.0f;
        g.setColour(juce::Colour(0xff263449));g.fillRect(0,0,getWidth(),25);
        g.setColour(juce::Colours::silver);g.setFont(11);
        for(int b=scrollBeat;b<scrollBeat+visibleBeats();b+=4){float x=label+(b-scrollBeat)*beatW;g.drawText("Bar "+juce::String(b/4+1),(int)x+3,2,(int)(beatW*4),20,juce::Justification::centredLeft);g.setColour(juce::Colour(0xff3a4658));g.drawVerticalLine((int)x,25,(float)getHeight());g.setColour(juce::Colours::silver);}
        for(int t=0;t<(int)state.tracks.size();++t){float y=25+t*rowH;g.setColour(t==selectedTrack?juce::Colour(0xff25374d):juce::Colour(0xff1a222e));g.fillRect(0.0f,y,(float)getWidth(),rowH-1);g.setColour(juce::Colours::lightgrey);g.drawText(state.tracks[(size_t)t].name,8,(int)y+4,label-16,20,juce::Justification::centredLeft);}
        for(const auto& c:state.clips){if(!juce::isPositiveAndBelow(c.track,(int)state.tracks.size()))continue;float x=label+(float)(c.startBeat-scrollBeat)*beatW,y=25+c.track*rowH+4,w=(float)c.lengthBeats*beatW-2;juce::Rectangle<float> r(x,y,juce::jmax(12.0f,w),rowH-9);auto col=c.audio?juce::Colour(0xff168c9d):juce::Colour(0xff3d67c5);g.setColour(col);g.fillRoundedRectangle(r,4);g.setColour(juce::Colours::white);g.drawText(c.name.isNotEmpty()?c.name:(c.audio?"Audio":"MIDI pattern"),r.reduced(5).toNearestInt(),juce::Justification::centredLeft);if(c.audio){std::vector<float> p;if(engine.getAudioWaveform(c.sourceSlot,p,juce::jlimit(32,1024,(int)r.getWidth()))){juce::Path wave;for(size_t i=0;i<p.size();++i){float px=r.getX()+2+(float)i/(float)p.size()*(r.getWidth()-4),mid=r.getCentreY(),h=p[i]*20;wave.startNewSubPath(px,mid-h);wave.lineTo(px,mid+h);}g.setColour(juce::Colour(0xffb4f0ee));g.strokePath(wave,juce::PathStrokeType(1));}}if(c.id==selectedClip){g.setColour(juce::Colours::white);g.drawRoundedRectangle(r,4,2);}g.setColour(juce::Colours::white);g.fillRect(r.getRight()-5.0f,r.getY(),5.0f,r.getHeight());}
        g.setColour(juce::Colour(0xffffa43a));g.drawVerticalLine(label+(int)((playheadBeat-scrollBeat)*beatW),0,(float)getHeight());
    }
    void mouseDown(const juce::MouseEvent& e) override
    { if(auto*c=hit(e.x,e.y)){selectedClip=c->id;selectedTrack=c->track;dragging=true;resize=e.x>right(*c)-9;startX=e.x;oldStart=c->startBeat;oldLen=c->lengthBeats;repaint();}else if(trackAt(e.y)>=0)selectedTrack=trackAt(e.y); }
    void mouseDrag(const juce::MouseEvent& e) override
    {if(!dragging)return;auto*c=selected();if(!c)return;double d=(e.x-startX)/beatW;if(resize)state.resizeClip(c->id,state.snapBeat(juce::jmax(0.25,oldLen+d)));else{int t=trackAt(e.y);state.moveClip(c->id,t<0?selectedTrack:t,state.snapBeat(juce::jmax(0.0,oldStart+d)));}repaint();}
    void mouseUp(const juce::MouseEvent&) override{dragging=resize=false;}
    void mouseDoubleClick(const juce::MouseEvent& e) override{if(auto*c=hit(e.x,e.y))state.splitClip(c->id,state.snapBeat(beatAt(e.x)));repaint();}
    bool keyPressed(const juce::KeyPress& k) override{if(k.getKeyCode()==juce::KeyPress::deleteKey&&selectedClip){state.deleteClip(selectedClip);selectedClip=0;repaint();return true;}return false;}
    std::function<void(const juce::String&)> onStatus;
private:
    int visibleBeats()const{return juce::jmax(1,(getWidth()-126)/(int)beatW);}
    int trackAt(int y)const{int t=(y-25)/58;return juce::isPositiveAndBelow(t,(int)state.tracks.size())?t:-1;}
    double beatAt(int x)const{return juce::jmax(0.0,(double)scrollBeat+(double)(x-126)/(double)beatW);}
    float right(const ArrangementClip& c)const{return 126+(float)(c.startBeat+c.lengthBeats-scrollBeat)*beatW;}
    ArrangementClip* hit(int x,int y){int t=trackAt(y);if(t<0)return nullptr;double b=beatAt(x);for(auto&c:state.clips)if(c.track==t&&b>=c.startBeat&&b<c.startBeat+c.lengthBeats)return &c;return nullptr;}
    ArrangementClip* selected(){for(auto&c:state.clips)if(c.id==selectedClip)return &c;return nullptr;}
    void importAudio(const juce::File& file,int track,double beat){int slot=-1;for(int i=0;i<AudioClipStore::numClips;++i)if(!engine.getAudioClipInfo(i).loaded){slot=i;break;}if(slot<0){if(onStatus)onStatus("Audio source pool full ("+juce::String(AudioClipStore::numClips)+" slots).");return;}juce::String error;if(!engine.loadAudioClip(slot,file,error)){if(onStatus)onStatus(error);return;}int id=state.addClip(track,state.snapBeat(beat),16,true,-1,slot);for(auto&c:state.clips)if(c.id==id)c.name=file.getFileNameWithoutExtension();repaint();}
    void refreshBuses(){bus.clear();for(int i=0;i<(int)state.buses.size();++i)bus.addItem(state.buses[(size_t)i].name,i+1);if(!state.buses.empty())bus.setSelectedId(1);loadBus();}
    void loadBus(){int i=bus.getSelectedId()-1;if(!juce::isPositiveAndBelow(i,(int)state.buses.size()))return;auto&b=state.buses[(size_t)i];source.setSelectedId(b.inputInsert+1,juce::dontSendNotification);destination.setSelectedId(b.output+1,juce::dontSendNotification);route.setToggleState(b.routingEnabled,juce::dontSendNotification);sidechain.setToggleState(b.sidechainEnabled,juce::dontSendNotification);threshold.setValue(b.thresholdDb,juce::dontSendNotification);ratio.setValue(b.ratio,juce::dontSendNotification);attack.setValue(b.attackMs,juce::dontSendNotification);release.setValue(b.releaseMs,juce::dontSendNotification);knee.setValue(b.kneeDb,juce::dontSendNotification);depth.setValue(b.sidechainAmount,juce::dontSendNotification);}
    void saveBus(){int i=bus.getSelectedId()-1;if(!juce::isPositiveAndBelow(i,(int)state.buses.size()))return;auto&b=state.buses[(size_t)i];b.inputInsert=source.getSelectedId()-1;b.output=destination.getSelectedId()-1;b.routingEnabled=route.getToggleState();b.sidechainEnabled=sidechain.getToggleState();b.thresholdDb=(float)threshold.getValue();b.ratio=(float)ratio.getValue();b.attackMs=(float)attack.getValue();b.releaseMs=(float)release.getValue();b.kneeDb=(float)knee.getValue();b.sidechainAmount=(float)depth.getValue();b.sidechainSource=juce::jmax(0,source.getSelectedId()-2);state.publishRuntime();}
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> canvasBounds;
    juce::TextButton addTrack,addMidi,importButton,addBus,route,sidechain;
    juce::ComboBox bus,source,destination;
    juce::Slider threshold,ratio,attack,release,knee,depth;
    AdvancedWorkflowState& state;AudioEngine& engine;float beatW=24;int scrollBeat=0,selectedTrack=0,selectedClip=0,startX=0;double oldStart=0,oldLen=4,playheadBeat=0;bool dragging=false,resize=false;
};

class AdvancedWorkflowWindow : public juce::DocumentWindow
{
    class Panel : public juce::Component
    {
    public:
        explicit Panel(AdvancedWorkflowState& s):state(s)
        {
            addAndMakeVisible(addTrack); addAndMakeVisible(addPattern); addAndMakeVisible(addAudio); addAndMakeVisible(trackSelector);
            addAndMakeVisible(split); addAndMakeVisible(undo); addAndMakeVisible(redo);
            addAndMakeVisible(addBus); addAndMakeVisible(routeBus); addAndMakeVisible(sidechain); addAndMakeVisible(grid); addAndMakeVisible(resizeClip); addAndMakeVisible(chordName); addAndMakeVisible(chordIntervals); addAndMakeVisible(addChord);
            addAndMakeVisible(status);
            addTrack.setButtonText("Add Playlist Track"); addPattern.setButtonText("Add MIDI Clip");
            addAudio.setButtonText("Add Audio Clip"); split.setButtonText("Split Selected Clip at 2 bars");
            undo.setButtonText("Undo"); redo.setButtonText("Redo"); addBus.setButtonText("Add Mixer Bus"); routeBus.setButtonText("Route Insert 1 -> 2");
            sidechain.setButtonText("Enable Sidechain on Bus 1"); grid.addItem("1/4",4);grid.addItem("1/8",8);grid.addItem("1/16",16);grid.setSelectedId(4); resizeClip.setButtonText("Resize last clip to 8 bars"); chordName.setTextToShowWhenEmpty("Custom chord name",juce::Colours::grey); chordIntervals.setTextToShowWhenEmpty("Intervals e.g. 0,3,7",juce::Colours::grey); addChord.setButtonText("Save custom chord");
            trackSelector.setTooltip ("Track for newly created arrangement clips");
            addTrack.onClick=[this]{state.addTrack();refresh();};
            addPattern.onClick=[this]{state.addClip(juce::jmax(0,trackSelector.getSelectedId()-1),0,4,false,0);refresh();};
            addAudio.onClick=[this]{state.addClip(juce::jmax(0,trackSelector.getSelectedId()-1),0,8,true,-1,0);refresh();};
            split.onClick=[this]{if(!state.clips.empty())state.splitClip(state.clips.back().id,state.clips.back().startBeat+2);refresh();};
            undo.onClick=[this]{state.undo();refresh();}; redo.onClick=[this]{state.redo();refresh();};
            addBus.onClick=[this]{state.addBus();refresh();}; routeBus.onClick=[this]{if(state.buses.empty())state.addBus();state.setBusRoute(0,1,2);refresh();}; sidechain.onClick=[this]{while(state.buses.size()<2)state.addBus();state.setSidechain(1,0,0.5f);refresh();};
            grid.onChange=[this]{state.setGridDivision(grid.getSelectedId());refresh();};
            resizeClip.onClick=[this]{if(!state.clips.empty())state.resizeClip(state.clips.back().id,32.0);refresh();};
            addChord.onClick=[this]{if(state.addCustomChord(chordName.getText(),chordIntervals.getText())){chordName.clear();chordIntervals.clear();}refresh();};
            refresh();
        }
        void resized() override
        {
            auto r=getLocalBounds().reduced(12); auto row=r.removeFromTop(34);
            addTrack.setBounds(row.removeFromLeft(145)); addPattern.setBounds(row.removeFromLeft(145)); addAudio.setBounds(row.removeFromLeft(135)); trackSelector.setBounds(row.removeFromLeft(150));
            row=r.removeFromTop(34); split.setBounds(row.removeFromLeft(240)); undo.setBounds(row.removeFromLeft(90)); redo.setBounds(row.removeFromLeft(90));
            row=r.removeFromTop(34); addBus.setBounds(row.removeFromLeft(110)); routeBus.setBounds(row.removeFromLeft(150)); sidechain.setBounds(row.removeFromLeft(170)); grid.setBounds(row.removeFromLeft(80)); resizeClip.setBounds(row.removeFromLeft(170));
            status.setBounds(r);
        }
    private:
        void refresh()
        {
            const int previous = trackSelector.getSelectedId();
            trackSelector.clear (juce::dontSendNotification);
            for (int i = 0; i < (int) state.tracks.size(); ++i)
                trackSelector.addItem (state.tracks[(size_t)i].name, i + 1);
            trackSelector.setSelectedId (juce::isPositiveAndBelow(previous - 1, (int)state.tracks.size()) ? previous : 1,
                                         juce::dontSendNotification);
            status.setText("Playlist tracks: "+juce::String(state.tracks.size())+"   Clips: "+juce::String(state.clips.size())+
            "   Mixer buses: "+juce::String(state.buses.size())+"   Grid: 1/"+juce::String(state.gridDivision*4)+
            "   Piano range: MIDI 0–127 (12 octaves available)",juce::dontSendNotification);
        }
        AdvancedWorkflowState& state; juce::TextButton addTrack,addPattern,addAudio,split,undo,redo,addBus,routeBus,sidechain,resizeClip;
        juce::ComboBox trackSelector, grid; juce::Label status; juce::TextEditor chordName,chordIntervals; juce::TextButton addChord;
    };
public:
    explicit AdvancedWorkflowWindow(AdvancedWorkflowState& s, AudioEngine& engine)
      : juce::DocumentWindow("MiniDAW — Arrangement / Mixer Routing / Sidechain Compressor",juce::Colour(0xff202329),juce::DocumentWindow::allButtons)
    { setUsingNativeTitleBar(true);setContentOwned(new GraphicalArrangementCanvas(s,engine),true);centreWithSize(1180,760);setResizable(true,true); }
    void closeButtonPressed() override { setVisible(false); }
};
} // namespace daw
