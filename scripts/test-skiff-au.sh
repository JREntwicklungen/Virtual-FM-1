#!/usr/bin/env bash
# Run after the Release AU build (CMake Unix Makefiles). Never installs the test binary.
set -euo pipefail
cd "$(dirname "$0")/../build-skiff-local/build"
export FM1_NO_DEVICE=1
clang++ -std=c++17 ../../tests/skiff_au_host.mm -framework Cocoa -framework AudioToolbox -o ../au_host
../au_host "$PWD/VirtualFM1_artefacts/Release/AU/Virtual FM-1.component/Contents/MacOS/Virtual FM-1"

# Inject deterministic stems into a disposable translation unit. Link it ahead
# of the shared-code archive, leaving the shipping objects untouched.
python3 - <<'PY'
from pathlib import Path
import shlex, subprocess
source = Path('../../plugin/PluginProcessor.cpp').read_text()
a = source.index('    allOutputs.clear();', source.index('void FM1Processor::processBlock('))
b = source.index('    bool multi=false;', source.index('void FM1Processor::renderSkiff('))
end = source.index('    midi.clear();', b)
routing = source[b:end].replace('felConvert_?skiffHostStems_:skiffStems_', 'signals')
Path('tone.cpp').write_text(source[:a] + """
    auto& all = allOutputs;
    auto main = getBusBuffer(all,false,0);
    const int n = all.getNumSamples();
    juce::AudioBuffer<float> signals(14,n);
    all.clear();
    for (int c=0;c<14;++c) {
        for (int i=0;i<n;++i)
            signals.setSample(c,i,float(0.02*std::sin(juce::MathConstants<double>::twoPi*(c+1)*i/256)));
        main.addFrom(c%2,0,signals,c,0,n);
    }
""" + routing + "    return;\n    }\n" + source[source.index('\n}',a)+2:])
Path('tone.mk').write_text("""include CMakeFiles/VirtualFM1.dir/flags.make
tone.o: tone.cpp
\tclang++ $(CXX_DEFINES) $(CXX_INCLUDES) $(CXX_FLAGS) -I../../plugin -c $< -o $@
""")
subprocess.run(['make','-f','tone.mk','tone.o'],check=True)
args = shlex.split(Path('CMakeFiles/VirtualFM1_AU.dir/link.txt').read_text())
i = args.index('-o')+1
args[i:i+1] = ['tone.bundle','tone.o']
subprocess.run(args,check=True)
PY
codesign -f -s - tone.bundle
../au_host "$PWD/tone.bundle" tones
