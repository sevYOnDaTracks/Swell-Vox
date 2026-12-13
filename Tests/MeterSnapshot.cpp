// Rendu hors ligne de l'indicateur avant / après, sur un signal de voix simulé.
// Usage : VoxMeterSnapshot <docs/swell-vox.png> <dossier de sortie>
// Écrit meter-wave.png (fenêtre complète, échelle 2x).
#include "../Source/VoxMeter.h"
#include <iostream>

static voxmeter::State simulate()
{
    voxmeter::State s;
    juce::Random rnd(42);
    int tick = 0;
    auto push = [&](float inDb) {
        // Chaîne compressée : moins de dynamique, crêtes légèrement rabotées, creux remontés.
        float outDb = inDb > -45 ? -8.f + (inDb + 8.f) * .42f + rnd.nextFloat() * 1.2f : inDb;
        s.push(juce::Decibels::decibelsToGain(inDb), juce::Decibels::decibelsToGain(outDb));
        ++tick;
    };
    // Phrases faites de syllabes (attaque vive, retombée), séparées de silences ; 1 tick = 33 ms.
    const int phrases[][2]{ { 0, 24 }, { 1, 50 }, { 0, 20 }, { 1, 62 }, { 0, 22 }, { 1, 60 } };
    for (auto& ph : phrases) {
        int end = tick + ph[1];
        while (tick < end) {
            if (ph[0] == 0) { push(-75.f + rnd.nextFloat() * 4); continue; }
            int len = 3 + rnd.nextInt(5);
            float peak = -19.f + rnd.nextFloat() * 15.f, floorDb = -34.f + rnd.nextFloat() * 10.f;
            for (int k = 0; k < len && tick < end; ++k)
                push(k == 0 ? peak - 4 : juce::jmax(floorDb, peak - (k - 1) * (peak - floorDb) / len * 1.4f));
        }
    }
    return s;
}

int main(int argc, char** argv)
{
    if (argc < 3) { std::cerr << "usage: VoxMeterSnapshot <screenshot.png> <outdir>\n"; return 1; }
    juce::File shot(juce::String::fromUTF8(argv[1])), outDir(juce::String::fromUTF8(argv[2]));
    outDir.createDirectory();
    auto base = juce::ImageFileFormat::loadFrom(shot);
    if (! base.isValid()) { std::cerr << "capture illisible\n"; return 2; }
    // La capture de référence contient la barre de fenêtre : on garde la zone éditeur (2000 x 1460).
    auto editor = base.getClippedImage({ 2, 116, 2000, 1460 }).createCopy();
    auto state = simulate();

    for (const char* file : { "meter-wave.png" }) {
        juce::Image img = editor.createCopy();
        {
            juce::Graphics g(img);
            g.addTransform(juce::AffineTransform::scale(2.f));
            g.setColour(juce::Colour(0xff1b1c20)); g.fillRect(22.f, 134.f, 956.f, 258.f);
            voxmeter::draw(g, { 27.f, 140.f, 946.f, 245.f }, state);
        }
        auto f = outDir.getChildFile(file);
        f.deleteFile();
        juce::FileOutputStream os(f);
        if (! os.openedOk() || ! juce::PNGImageFormat().writeImageToStream(img, os)) { std::cerr << "écriture impossible\n"; return 3; }
        std::cout << f.getFullPathName() << "\n";
    }
}
