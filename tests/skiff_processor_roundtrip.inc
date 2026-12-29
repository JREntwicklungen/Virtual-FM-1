// Included only by the disposable macOS routing test processor.
extern "C" void skf_test_tempo(uint32_t);
extern "C" uint32_t skf_test_get_tempo();
static void checkSkiffProject() {
    auto sourceProcessor = std::make_unique<FM1Processor>();
    sourceProcessor->setFirmware("skiff");
    auto engine = sourceProcessor->currentSkiff();
    if (!engine) std::abort();
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor(sourceProcessor->createEditor());
        bool found=false;
        juce::ToggleButton* background=nullptr;
        juce::TextButton* followButton=nullptr;
        for(auto* child:editor->getChildren()) if(auto* panel=dynamic_cast<SkiffUsb*>(child)){
            if(!panel->isVisible()) std::abort();
            for(auto* item:panel->getChildren()){
                if(auto* label=dynamic_cast<juce::Label*>(item))
                    if(label->isVisible() && label->getText().endsWith(" /   Auto"))
                        std::printf("Auto MIDI: %s\n",label->getText().toRawUTF8());
                if(auto* button=dynamic_cast<juce::TextButton*>(item))
                    if(button->getButtonText()=="Follow Hardware"){found=true;followButton=button;}
                if(auto* toggle=dynamic_cast<juce::ToggleButton*>(item))
                    if(toggle->getButtonText()=="Keep following when closed") background=toggle;
            }
        }
        if(!found || !background || background->getToggleState() || sourceProcessor->skiffFollow.active()) std::abort();
        // Explicit opt-in for read-only testing with an attached device.
        if(std::getenv("FM1_CHECK_FOLLOW")){
            const bool keep=std::getenv("FM1_TEST_MASTER")!=nullptr;
            if(!followButton->isEnabled()) std::abort();
            background->setToggleState(keep,juce::dontSendNotification);
            background->onClick();
            followButton->onClick();
            juce::Thread::sleep(600);
            if(!sourceProcessor->skiffFollow.active()) std::abort();
            editor.reset();
            if(sourceProcessor->skiffFollow.active()!=keep) std::abort();
            sourceProcessor->skiffFollow.stop();
            std::puts(keep ? "Background follow OK" : "Editor close stopped follow OK");
        }
    }
    engine->dawMode(true);
    skf_test_tempo(153);
    sourceProcessor->skiffDaw=true;
    sourceProcessor->skiffSplit=true;
    juce::MemoryBlock state;
    sourceProcessor->getStateInformation(state);
    auto restored=std::make_unique<FM1Processor>();
    restored->setStateInformation(state.getData(),int(state.getSize()));
    auto other=restored->currentSkiff();
    if(!other || other==engine || !restored->skiffSplit || !restored->skiffDaw) std::abort();
    other->flash(false);
    if(skf_test_get_tempo()!=153) std::abort();
    skf_test_tempo(99);
    engine->flash(false);
    if(skf_test_get_tempo()!=153) std::abort();
    std::puts("SKIFF processor state roundtrip OK");
}
