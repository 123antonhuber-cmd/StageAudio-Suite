#pragma once

#include "Core/RecTypes.h"
#include "StageRecLookAndFeel.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <memory>
#include <vector>

namespace stagerec
{

class ProfileEditorContent : public juce::Component
{
public:
    ProfileEditorContent(const RecProfile& initialProfile,
                         std::function<void(const RecProfile&)> onSaveCallback);

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void loadProfileToFields(const RecProfile& p);
    RecProfile buildProfileFromFields() const;
    void rebuildTrackRows();
    void layoutTrackRows();
    void updateChannelComboOptions(size_t rowIdx);

    struct TrackRowWidget
    {
        std::unique_ptr<juce::Label> idxLabel;
        std::unique_ptr<juce::TextEditor> nameEdit;
        std::unique_ptr<juce::TextButton> stereoBtn;
        std::unique_ptr<juce::ComboBox> recInBox;
        std::unique_ptr<juce::ComboBox> vscOutBox;
        std::unique_ptr<juce::ComboBox> wingChBox;
        std::unique_ptr<juce::ToggleButton> armBtn;
        std::unique_ptr<juce::TextButton> upBtn;
        std::unique_ptr<juce::TextButton> downBtn;
        std::unique_ptr<juce::TextButton> delBtn;
    };

    RecProfile workingProfile;
    std::function<void(const RecProfile&)> onSave;

    juce::Label nameLbl { {}, "Profil-Name:" };
    juce::TextEditor nameEdit;
    juce::ToggleButton lockedToggle { utf8("Schreibschutz (nicht überschreiben)") };

    juce::Label rootDirLbl { {}, "Aufnahme-Ordner:" };
    juce::TextEditor rootDirEdit;
    juce::TextButton browseDirBtn { "Durchsuchen..." };

    juce::Label sourceLbl { {}, "Audio-Quelle:" };
    juce::ComboBox sourceBox;
    juce::Label formatLbl { {}, "Output-Format:" };
    juce::ComboBox formatBox;
    juce::Label stereoModeLbl { {}, "Stereo-Spuren:" };
    juce::ComboBox stereoModeBox;

    juce::Label preRollLbl { {}, "Pre-Roll:" };
    juce::ComboBox preRollBox;
    juce::Label postRollLbl { {}, "Post-Roll:" };
    juce::ComboBox postRollBox;

    juce::ToggleButton wingOscToggle { "WING OSC (MAIN / ALT):" };
    juce::TextEditor wingHostEdit;
    juce::TextEditor wingPortEdit;
    juce::Label timeoutLbl { {}, "ALT-Auto-Revert:" };
    juce::ComboBox timeoutBox;

    juce::Viewport trackViewport;
    std::unique_ptr<juce::Component> trackListContainer;
    std::vector<TrackRowWidget> rowWidgets;

    juce::TextButton addTrackBtn { utf8("+ Spur hinzufügen") };
    juce::TextButton loadDefaultPlanBtn { utf8("Sound Celebration WING-Plan laden") };
    juce::TextButton cancelBtn { "Abbrechen" };
    juce::TextButton saveBtn { "Speichern" };
    std::unique_ptr<juce::FileChooser> activeChooser;
};

class ProfileEditorDialog
{
public:
    static void show(juce::Component* parentComponent,
                     const RecProfile& profile,
                     std::function<void(const RecProfile&)> onSave);
};

} // namespace stagerec
