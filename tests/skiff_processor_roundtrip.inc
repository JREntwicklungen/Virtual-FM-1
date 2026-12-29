// Included only by the disposable macOS routing test processor.
extern "C" void skf_test_tempo(uint32_t);
extern "C" uint32_t skf_test_get_tempo();
static void checkSkiffProject() {
    auto sourceProcessor = std::make_unique<FM1Processor>();
    sourceProcessor->setFirmware("skiff");
    auto engine = sourceProcessor->currentSkiff();
    if (!engine) std::abort();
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
