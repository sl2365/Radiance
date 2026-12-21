"""Check that the expanded FX layouts share a single fixed compact grid."""
import re
from pathlib import Path
s=(Path(__file__).resolve().parents[1]/"source"/"PluginEditor.cpp").read_text()
first,pitch,width=(int(re.search(r"constexpr int "+key+r" = (\d+);",s)[1]) for key in ("compactFirstCentre","compactPitch","compactValueWidth"))
centres=[first+pitch*i for i in range(5)]
assert centres==[492,564,636,708,780]
assert width==pitch==72
assert centres[0]-width//2>=454
assert centres[-1]+width//2<=835
assert "placeCompactFx(drumsDials[i], static_cast<int>(i % 5), static_cast<int>(i / 5));" in s
assert "const int y = row == 0 ? 78 : 154;" in s
expected={"Attack":(0,0),"Sustain":(1,0),"Sensitivity":(2,0),"DetectorFrequency":(3,0),
          "DecayTime":(3,0),"BodyWeight":(3,0),"AttackTime":(0,1),"SustainTime":(1,1),
          "Softness":(2,1),"HighAttack":(3,1),"HighSustain":(4,1)}
actual={name:(int(col),int(row)) for name,col,row in re.findall(r"placeCompactFx\(transient(\w+)Dial, (\d), (\d)\);",s)}
assert actual==expected
exciteExpected={"Dial":(0,0),"FocusDial":(1,0),"BandFrequencyDial":(1,0),"DriveDial":(2,0),"BandwidthDial":(3,0),
                "OrderDial":(0,1),"SecondDial":(0,1),"ThirdDial":(1,1),"FourthDial":(2,1),"ToneDial":(3,1),"DynamicsDial":(4,1)}
exciteActual={name:(int(col),int(row)) for name,col,row in re.findall(r"placeCompactFx\(excite(\w+), (\d), (\d)\);",s)}
assert exciteActual==exciteExpected
spectralExpected={"Amount":(0,0),"Response":(1,0),"Range":(2,0),"BoostFloor":(3,0),
                  "Tilt":(0,1),"Focus":(1,1),"Width":(2,1),"Lift":(3,1),"Cut":(3,1),
                  "Attack":(3,1),"DynamicAttack":(3,1),"Sensitivity":(4,1),"Sustain":(4,1)}
spectralActual={name:(int(col),int(row)) for name,col,row in re.findall(r"placeCompactFx\(spectral(\w+)Dial, (\d), (\d)\);",s)}
assert spectralActual==spectralExpected
# All four selectors share exactly the same x position and width, with
# eight pixels of clearance inside the middle panel (right edge 836).
menuX,menuWidth=(int(re.search(r"constexpr int "+key+r" = (\d+);",s)[1]) for key in ("compactMenuX","compactMenuWidth"))
assert menuX == 738 and menuWidth == 90
assert menuX+menuWidth == 836-8
# The new inset overlaps only the transparent outer margin of the wide
# slider parent. The 35-pixel-high rotary body stays well clear.
assert menuX-centres[3] >= 30
assert "label.setBounds(compactMenuX, labelY, compactMenuWidth, 13);" in s
assert "box.setBounds(compactMenuX, boxY, compactMenuWidth, fxDropdownHeight);" in s
for stem,y1,y2 in (("exciteMode",76,89),("exciteOversampling",111,124),("spectralMode",76,89),("transientMode",76,89),("transientAudition",111,124)):
    assert f"placeCompactMenu({stem}Label, {stem}Box, {y1}, {y2});" in s
assert "setTextBoxStyle(juce::Slider::TextBoxBelow, false, compactValueWidth, 14)" in s
assert "setBounds(centre - compactValueWidth / 2, y + 13, compactValueWidth, 49)" in s
print("Shared compact grid: identical 72 px column pitch, 76 px row pitch, full-width values and shared 8 px right menu inset.")

# BASS has its existing distinct dense grid and selector width. The quality
# selector stacks in the free space between the upper and lower rotary rows.
assert "bassModeBox.setBounds(714, 89, 114, fxDropdownHeight);" in s
assert "bassOversamplingLabel.setBounds(714, 111, 114, 13);" in s
assert "bassOversamplingBox.setBounds(714, 124, 114, fxDropdownHeight);" in s
assert 714+114==836-8 and 124+20<159

# All three selectors use the same radio rail right of the last large knob.
for stem in ("air", "warmth", "presence"):
    assert f"placeQualityRadios({stem}OversamplingLabel, {stem}OversamplingRadios);" in s
    assert f"for (auto& radio : {stem}OversamplingRadios) radio.setVisible(" in s
for stem in ("air", "warmth"):
    assert f"{stem}ModeBox.setBounds(704, 87, 122, fxDropdownHeight);" in s
assert "heading.setBounds(788, 150, 38, 13);" in s
assert "radios[i].setBounds(784, 163 + static_cast<int>(i) * 17, 42, 17);" in s
assert 784 >= 710 + 60//2 + 76//2 and 784+42==836-10
assert "airVisible && radiancefx::harmonic::AirQuality::supportsMode(airMode)" in s
assert "presenceVisible && radiancefx::harmonic::PresenceQuality::supportsMode(presenceMode)" in s
assert "airOversamplingBox" not in s and "warmthOversamplingBox" not in s
print("Quality radio rail: shared coordinates, original knob clearance, supported mode visibility.")

# Every FX dropdown uses the same 20 px height; widths are preserved.
assert "constexpr int fxDropdownHeight = 20;" in s
assert "box.setBounds(x, labelY + 13, width, fxDropdownHeight);" in s
for stem in ("presence", "phase", "stereo"):
    assert f"placeMode({stem}ModeLabel, {stem}ModeBox, 704, 74, 122);" in s
for stem in ("bassMode", "bassOversampling", "airMode", "warmthMode", "maximizeLook", "maximizeOversampling", "maximizeMode"):
    assert re.search(rf"{stem}Box\.setBounds\([^\n]+, fxDropdownHeight\);", s)
assert "kickOversamplingLabel.setBounds(676, 70, 24, 16);" in s
assert "kickOversamplingRadios[i].setBounds(700 + static_cast<int>(i) * 42, 70, 42, 16);" in s
assert 700+3*42 == 836-10 and 70+16==86
print("All FX dropdowns use 20 px height; KICK OS fits the existing heading row.")
