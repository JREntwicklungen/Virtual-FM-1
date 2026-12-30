#pragma once

#include <array>

#include <juce_audio_utils/juce_audio_utils.h>

#include "IconButton.h"
#include "Panels.h"
#include "FeluccaPanel.h"
#include "Fm1OpenPanel.h"
#include "Fm1SeqPanel.h"
#include "PluginProcessor.h"
#if FM1_SKIFF
 #include "SkiffUsb.h"
 #include "SkiffOptions.h"
#endif

class FM1Editor : public juce::AudioProcessorEditor,
                  private juce::MidiKeyboardState::Listener {
public:
    explicit FM1Editor(FM1Processor&);
    ~FM1Editor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void handleNoteOn(juce::MidiKeyboardState*, int ch, int note, float vel) override;
    void handleNoteOff(juce::MidiKeyboardState*, int ch, int note, float vel) override;

    void showFirmware();                                  // the editor for the instance's firmware
    void chooseFirmware(const juce::String& id);         // from the dropdown
    void offerSwitch(const fm1::Identity& synth);        // a synth with another firmware connected

    FM1Processor& proc_;
    DropDownLists<juce::LookAndFeel_V4> lnf_;   // (declared before the components that use it)
    int safeRetries_ = 0;   // iOS: layouts tried before its window (and so its safe area) exists
    juce::TooltipWindow tooltips_{this, 600};
    bool askingSwitch_ = false;
    juce::ComboBox firmware_;
    IconButton audioSettings_{"Audio/MIDI", IconButton::Icon::Settings};   // the app only (in a host, the host chooses): for every firmware
    void showAudioSettings();
    juce::Label unsupported_;
   #if FM1_SKIFF
    juce::TextButton skiffImport_{"Import SKIFF backup..."},skiffPlay_{"Play / Stop"};
    juce::Label skiffHelp_;
   #if JUCE_MAC
    juce::TextButton editSkiff_{"Open SKIFF Editor"};
    std::unique_ptr<juce::Component> skiffWeb_;
    void showSkiffWeb(bool);
   #endif
    SkiffUsb skiffUsb_{proc_};
    SkiffOptions skiffOptions_{proc_};
    std::unique_ptr<juce::FileChooser> skiffChooser_;
   #endif
   #if FM1_FELUCCA
    std::unique_ptr<FeluccaPanel> felucca_;   // while set to Felucca or SLOOP
    juce::String feluccaFor_;                 // which of them it was built for
    std::unique_ptr<Fm1OpenPanel> fm1open_;   // while set to FM1 Open: its front panel and screen, and its sync
    std::unique_ptr<ChoralRootPanel> choralroot_;   // while set to ChoralRoot: its front panel and its backup
   #endif
    juce::TabbedComponent tabs_{juce::TabbedButtonBar::TabsAtTop};
    LibraryPanel library_;
    FmEditorPanel fm_;
    FxPanel fx_;
    Fm1SeqPage seq_;
    ScrollPage seqPage_{seq_, [this] { return seq_.contentHeight(); }};   // (scrolls on a phone)
    ArpPanel arp_;
    SettingsPanel settings_;
    void applyKeyboardVelocity();
    juce::MidiKeyboardState keyState_;
    std::array<int, 128> noteChannel_{};   // the channel each held key's note-on went to (Felucca: the selected part's)
    juce::MidiKeyboardComponent keyboard_{keyState_, juce::MidiKeyboardComponent::horizontalKeyboard};
};
