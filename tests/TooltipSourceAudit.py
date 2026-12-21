"""Source-level tooltip wiring checks; actual JUCE hover verification is in-host."""
import re
from pathlib import Path

root = Path(__file__).resolve().parent.parent / "source"
editor = (root / "PluginEditor.cpp").read_text()
processor = (root / "PluginProcessor.cpp").read_text()
names = dict(re.findall(r'ParameterID\("([^"]+)",\s*1\),\s*"([^"]+)"', processor))
names.update({"mix": "Mix", "output": "Output"})
modules = ("Excite", "Bass", "Air", "Warmth", "Presence", "Spectral",
           "Transient", "Stereo", "Phase", "Maximize", "Kick", "Drums")
overrides = dict(re.findall(r'if \(id == "([^"]+)"\) return "([^"]+)";',
                            editor.split("juce::String controlHelp", 1)[0]))
titles = {}
for ident, caption, description in re.findall(
        r'addDial\(\s*"([^"]*)"\s*,\s*"([^"]*)"\s*,\s*"([^"]*)"', editor):
    title = names[ident] if ident else caption
    for module in modules:
        if ident.lower().startswith(module.lower()) and title.startswith(module + " "):
            title = title[len(module) + 1:]
            break
    title = overrides.get(ident, title).upper()
    assert title and description and not title.startswith("RADIANCE ")
    assert not description.upper().startswith(title + " |")
    titles[ident or "theme"] = title

for ident, expected in {
    "maximizeAmount": "AMOUNT", "kickPressure": "PRESSURE",
    "transientAttackTime": "ATTACK TIME", "transientSustainTime": "SUSTAIN TIME",
    "maximizeRelease": "RELEASE", "kickComp": "COMPRESSION",
    "drumsAttack": "ATTACK", "drumsRelease": "RELEASE",
    "maximizeAdapt": "ADAPTATION", "output": "OUTPUT"
}.items():
    assert titles[ident] == expected, (ident, titles[ident])
assert len(re.findall(r'configureCombo\(\w+ModeBox, \w+ModeLabel, "MODE"', editor)) == 10
assert 'maximizeLookLabel, "Lookahead"' in editor
assert 'maximizeOversamplingLabel, "Oversampling"' in editor
assert 'exciteOversamplingLabel, "Oversampling"' in editor
assert 'bassOversamplingLabel, "Oversampling"' in editor
for stem in ("air", "warmth", "presence", "kick"):
    assert f"configureQualityRadios({stem}OversamplingLabel, {stem}OversamplingRadios" in editor
assert 'heading.setName("Oversampling");' in editor and 'radio.setName("Oversampling");' in editor
assert 'radio.setTooltip(juce::String(captions[i]) + ": " + tooltip);' in editor
assert '"TP","True Peak"' in editor
for label, slider in [("attackLabel", "attackSlider"), ("releaseLabel", "releaseSlider"),
                      ("gateAttackLabel", "gateAttackSlider"), ("gateReleaseLabel", "gateReleaseSlider"),
                      ("startLabel", "startSlider"), ("endLabel", "endSlider"),
                      ("peakLabel", "peakSlider"), ("moveLabel", "moveSlider"),
                      ("shortGateLabel", "shortGateSlider"), ("longGateLabel", "longGateSlider")]:
    assert f"{label}.setName({slider}.getName());" in editor
    assert f"{label}.setTooltip({slider}.getTooltip());" in editor
assert 'parameterHelp(dial->helpTitle, dial->help)' in editor
assert 'parameterHelp(pointer->helpTitle, pointer->help)' in editor
assert editor.count('controlHelp(event.eventComponent,') == 2
assert 'title = "Radiance"' not in editor and 'title = "Sequencer"' not in editor
assert 'selector.setTooltip(moduleDescriptions[i]);' in editor
assert 'power.setTooltip(moduleDescriptions[i]);' in editor
assert 'setTooltip("DELTA:' not in editor
assert 'Randomise DIST' not in editor
print(f"Tooltip source audit passed: {len(titles)} unique dial titles, 10 mode selectors, quality controls, sequencer headings and module LEDs.")
