#pragma once
// Noms et explications des réglages montrés dans le panneau des curseurs (voir ParamGuide.h).
// Une ligne par réglage : nom donné par le plugin (avec ou sans sa parenthèse) | nom affiché (vide : inchangé) | explication
//   nom « - »  : réglage retiré du panneau (étalonnage interne, affichage seulement)
//   nom « @x » : interrupteur ON / OFF du plugin lui-même -> « Bypass · x »
//   nom « !x » : bouton poussoir (actif tant qu'on appuie)
#include <juce_core/juce_core.h>
#include <map>

namespace ParamTexts
{
    struct Entry { juce::String name, hint; };
    struct Section { const char* plugin; const char* text; };

    static const Section kSections[] = {
    // ---- tous les plugins
    { "*", R"(
Footswitch|@pedal footswitch|The pedal's own footswitch
Footswitch (On)|@pedal footswitch|The pedal's own footswitch
Effect On|@pedal footswitch|The pedal's own footswitch
Effect On (footswitch)|@pedal footswitch|The pedal's own footswitch
Effect On (Bypass switch)|@pedal footswitch|The pedal's own footswitch
Engage|@pedal footswitch|The pedal's own footswitch
On|@pedal footswitch|The pedal's own footswitch
Pedal Bypass|@pedal footswitch|The pedal's own footswitch
Bypass|@pedal footswitch|The pedal's own footswitch
Power|@plug-in power|The plug-in's own POWER switch
On/Off|@plug-in switch|The plug-in's own ON / OFF switch
Active|@plug-in switch|The plug-in's own ON / OFF switch
Enable|@plug-in switch|The plug-in's own ON / OFF switch
Mix||Balance between the dry and the treated sound
Blend||Balance between the dry and the treated sound
Dry||Level of the untouched sound
Level||Output level of the effect
Volume||Output level
Master||Overall output level
Output||Output level
Output Gain||Output level
Output Level||Output level
Input||Level going into the effect
Input Gain||Level going into the effect
Gain||Amount of gain
Mode||Way the effect works
Drive||Amount of saturation
Distortion||Amount of distortion
Tone||Darker on the left, brighter on the right
Bass||Low frequencies
Low Mids||Low mid frequencies
Mid||Mid frequencies
Mids||Mid frequencies
Middle||Mid frequencies
High Mids||High mid frequencies
Treble||High frequencies
Presence||Upper highs: attack and air
Threshold||Level where it starts to act
Ratio||How strongly it compresses
Rate||Modulation speed
Speed||Modulation speed
Depth||Modulation amount
Feedback||Number of repeats
Time||Delay time
Delay||Delay time
Delay Time||Delay time
Predelay||Gap before the reverb starts
Decay||How long the sound takes to die away
Size||Size of the space
Width||Stereo width
Low Cut||Removes the lows below this frequency
High Cut||Removes the highs above this frequency
Low cut||Removes the lows below this frequency
High cut||Removes the highs above this frequency
Noise Gate||Cuts the noise between the notes
Tempo Sync||Locked to the tempo of REAPER
Tempo sync||Locked to the tempo of REAPER
Host Sync||Locked to the tempo of REAPER
Sync||Locked to the tempo of REAPER
Sync DAW||Locked to the tempo of REAPER
Oversampling||Cleaner highs for more CPU
Oversampling 4x||Cleaner highs for more CPU
Stereo Link||Same action on the left and on the right
Auto Gain||Keeps the same loudness
Trails||The repeats ring out when the effect is switched off
Tails||The reverb rings out when the effect is switched off
Freeze||Holds the sound endlessly
Peak Protect||Soft limit at -1 dB
Channels||Mono: same sound on both sides
Stereo Mode||How the repeats are spread in stereo
Output Mode||What comes out on each side
Output mode||What comes out on each side
Gate||Cuts the noise below this level
Panic||Amount of random disorder
Chaos||Amount of random disorder
Rise Time||Time to climb up to the octave
Rise Rhythm||Length of the rise when Rise Sync is on
Rise Sync||Rise time taken from the tempo
+1 Octave||One octave up
+2 Octave||Two octaves up
Mute A||Silences A
Mute B||Silences B
Reverb Mix||Amount of reverb
Reverb Decay||Length of the reverb
Reverb Amount||Amount of reverb
Vibrato Rate||Speed of the vibrato
Vibrato Depth||Depth of the vibrato
LFO Wave||Shape of the modulation
LFO Rate||Speed of the modulation
LFO Waveform||Changes the shape of the wave
True Peak||The ceiling also holds between the samples
Noise Shaping||Pushes the dither noise where it is less heard
DC Filter||Removes the DC offset
Auto Release||The release follows the music
Multiband||Works on several bands instead of one
Swing||Delays every other note
Humanize||Small timing differences, as if played by hand
Polyphony||Number of notes at the same time
Glide||Slide between two notes
Transpose||Shift in semitones
Tempo||Tempo when it does not come from REAPER
Width||Stereo width: 0 % = mono
Stereo spread||Widens the effect in stereo
Hold = Momentary||A long press works only while you hold it
MIDI Channel||MIDI channel the plug-in listens to
MIDI channel (0 = omni)|MIDI Channel|0 = all the channels
MIDI Footswitch Mode||Latching: the pedal sends 127 / 0. Momentary: each press toggles
MIDI Footswitch|MIDI Footswitch Mode|Latching: the pedal sends 127 / 0. Momentary: each press toggles
MIDI footswitch momentary|MIDI Footswitch Momentary|ON: each press toggles, for a pedal that sends 127 then 0
Footswitch CC momentary|MIDI Footswitch Momentary|ON: each press toggles, for a pedal that sends 127 then 0
Switch CC momentary|MIDI Switch Momentary|ON: each press toggles, for a pedal that sends 127 then 0
MIDI Pedal Invert||Reverses the travel of the expression pedal
)" },

    // ---- drive, fuzz, ampli
    { "noize", R"(
Panic||Two extra voices around the octave, louder and more detuned
Chaos||Cuts the sound into grains read at random places
Speed||Tiny loop before the octave: hollow, then rings like a tube
Rise||Time to climb up to the octave
Input||Level before the effect, also at rest
Gate||Cuts the noise below this level
Blend||100 %: effect only, around 50 %: the guitar stays underneath
Output||Level after the effect, also at rest
Hold / Latch||How the two octave footswitches work
+1 Octave|+1 Octave footswitch|One octave up
+2 Octave|+2 Octave footswitch|Two octaves up
Sound||Original: raw grain. Clean: smooth octave
Rise Sync||Rise time taken from the tempo
Rise Rhythm||Length of the rise when Rise Sync is on
Speed Sync||Speed taken from the tempo
Sub Octave||Adds the guitar one octave down
Both Octaves||+1 and +2 can sound together
Arp|Arpeggiator|The held note becomes a pattern of notes
Arp Pattern||Notes played by the arpeggiator
Arp Rate||Speed of the arpeggiator
Cal Panic|-|
Cal Panic Rate|-|
Cal Chaos|-|
Cal Speed|-|
Cal Loop|-|
Cal Kick 2|-|
Cal Wet|-|
Cal Gate Release|-|
)" },
    { "doorn", R"(
Gain||Amount of distortion
Boost||Level of the boost, heard when the BOOST footswitch is on
Level||Output level
EQ||Puts the 3-band EQ in or out of the circuit
Mode||Voicing of the distortion
Boost Footswitch||Switches the boost on
)" },
    { "strong pickle", R"(
Loudness||Output level
Sustain||Amount of fuzz
Filter||Darker on the left, brighter on the right
Crunch||How hard the fuzz clips
Scoop||Digs the mids: more lows and highs
Octave||Adds a fat or a bright octave to the fuzz
Voice||Internal trim of the pedal
Clip||Internal trim of the pedal
)" },
    { "screamer", R"(
Drive||Amount of overdrive
Level||Output level
)" },
    { "darkbass", R"(
Master||Overall output level
Blend||Clean on the left, distorted on the right
Level||Level of the distorted path
Drive||Amount of distortion
Grunt||Lows that go into the distortion
Attack||Highs that go into the distortion
Low Mid Switch|Low Mids frequency|Frequency of the Low Mids knob
High Mid Switch|High Mids frequency|Frequency of the High Mids knob
Active Cab|Cabinets|Switches the speaker section on
Distortion|Distortion footswitch|Switches the distorted path on
Model||Voicing of the preamp
Input Gain||Level going into the preamp
Output Gain||Level after everything else
EQ Mode||Linked: one EQ. Unlinked: this model has its own EQ
Low Mid Switch Unlinked|Low Mids frequency|Frequency of the Low Mids knob
High Mid Switch Unlinked|High Mids frequency|Frequency of the High Mids knob
Bass Unlinked|Bass|Low frequencies, EQ of this model
Low Mids Unlinked|Low Mids|Low mid frequencies, EQ of this model
High Mids Unlinked|High Mids|High mid frequencies, EQ of this model
Treble Unlinked|Treble|High frequencies, EQ of this model
Cab 1 Active|Cab 1|Switches the first cabinet on
Cab 2 Active|Cab 2|Switches the second cabinet on
Tweeter 1 Level||Level of the tweeter of cabinet 1
Tweeter 2 Level||Level of the tweeter of cabinet 2
Cab 1 Position||Microphone from the centre to the edge of the speaker
Cab 2 Position||Microphone from the centre to the edge of the speaker
Cab 1 Distance||Distance of the microphone
Cab 2 Distance||Distance of the microphone
Cab 1 Mic IR|Cab 1 Microphone|Microphone in front of the cabinet
Cab 2 Mic IR|Cab 2 Microphone|Microphone in front of the cabinet
Cab 1 Phase||Polarity of the first cabinet
Cab 2 Phase||Polarity of the second cabinet
Gate||Cuts the noise below this level (dB)
)" },
    { "peachy", R"(
Master (preamp level)|Preamp Master|Output level of the preamp
Gain (preamp)|Preamp Gain|Amount of preamp drive
Volume (fuzz level)|Fuzz Volume|Output level of the fuzz
Distortion (fuzz)|Fuzz Distortion|Amount of fuzz
Bass|Preamp Bass|Low frequencies of the preamp
Mid|Preamp Mid|Mid frequencies of the preamp
Treble|Preamp Treble|High frequencies of the preamp
Tone (fuzz)|Fuzz Tone|Darker on the left, brighter on the right
Presence|Preamp Presence|Upper highs of the preamp
Octave||Adds the guitar one octave down before the pedal
Preamp Footswitch|@preamp footswitch|The left footswitch of the pedal: preamp side
Fuzz Footswitch|@fuzz footswitch|The right footswitch of the pedal: fuzz side
)" },
    { "anode", R"(
Tube Model||Power tubes of the amplifier
Topology||One tube, or two tubes that share the work
Triode / Pentode||Triode: softer and rounder. Pentode: louder and tighter
Depth||Low resonance of the speaker
Contour||Presence: attack in the highs
Volume||Drives the power tubes, then saturates them
)" },
    { "ampire", R"(
Input||Level going into the capture
Bass||Low frequencies, 5 = neutral
Middle||Mid frequencies, 5 = neutral
Treble||High frequencies, 5 = neutral
Output||Output level
A2 size||Size of the A2 captures: smaller uses less CPU
Gain step||Gain of the capture, when it holds several
Tone stack on|Tone stack|Puts Bass, Middle and Treble in or out
Output mode||How the output level is set for each capture
Calibrate input||Matches your level to the one used for the capture
Interface level||Input level of your audio interface, for the calibration
Anti-aliasing||Cleaner highs for more CPU
Input channel||Side of the track that feeds the amp
Capture gain||Gain knob of the captured amp
Capture bass||Bass knob of the captured amp
Capture middle||Middle knob of the captured amp
Capture treble||Treble knob of the captured amp
Capture boost||Boost of the captured amp
Capture presence||Presence knob of the captured amp
Capture master||Master knob of the captured amp
Capture control 1||Extra knob of the captured amp
Capture control 2||Extra knob of the captured amp
Capture control 3||Extra knob of the captured amp
MixForm on|MixForm|Switches the finishing section on
MixForm rig in||Level going into MixForm
MixForm pick||Attack of the notes: stronger or softer
MixForm tightness||Lows: tighter or thicker
MixForm sub||Very low frequencies
MixForm depth||Low mids
MixForm focus||Mids
MixForm edge||High mids
MixForm sparkle||Highs
MixForm air||Very high frequencies
MixForm rig out||Level after MixForm
MixForm character||Older sound on the left, modern on the right
MixForm low cut||Removes the lows below this frequency
MixForm high cut||Removes the highs above this frequency
MixForm soft clip||Rounds the peaks at the output
)" },
    { "impulse", R"(
Mix A/B||Balance between the two impulse responses
Overload||Speaker pushed into saturation, before the IRs
Variphi||Tiny delay of B (0 to 1 ms): phase between the two mics
Level A||Level of the impulse response A
Level B||Level of the impulse response B
Phase invert A||Flips the polarity of A
Phase invert B||Flips the polarity of B
Normalize IRs||Every impulse response at the same loudness
)" },

    // ---- hauteur, synthé, wah
    { "wharry", R"(
Program (selector)|Program|Interval played by the pedal
Expression Pedal (toe up 0 % / toe down 100 %)|Expression Pedal|0 % = toe up, 100 % = toe down
Classic / Chords (switch)|Chords mode|OFF: single notes. ON: chords
Chords Studio HQ engine (adds latency)|Chords Studio HQ|Finer engine for chords, adds latency
Glide (pedal smoothing)|Glide|Smooths the moves of the pedal
Tone||Darker shifted voice towards the left
Mix||100 %: shifted sound only
Pedal Calibration Heel (min)|-|
Pedal Calibration Toe (max)|-|
Respond to MIDI Program Change|MIDI Program Change|A Program Change message picks the program
)" },
    { "crycat", R"(
Wah Pedal (heel 0 % / toe 100 %)|Wah Pedal|0 % = heel, 100 % = toe
Range (selector)|Range|Frequencies swept by the pedal
Q (resonance)|Q|Narrower and more vocal towards the right
Purr (inductor grit)|Purr|Grit of the inductor
Boost (0 to +15 dB)|Boost|Extra level while the wah is on
Auto-Engage (MAN / AUTO switch)|Auto-Engage|The wah switches on when the pedal moves
Pedal Glide (smoothing)|Pedal Glide|Smooths the moves of the pedal
Auto-Engage Release (heel rest time)|Auto-Engage Release|Rest time on the heel before it switches off
Pedal Calibration Heel (min)|-|
Pedal Calibration Toe (max)|-|
Respond to MIDI Program Change|MIDI Program Change|Program Change 1 to 10 load the presets
MIDI Switches Latching (127 = on / 0 = off)|MIDI Switches Latching|ON: 127 = on, 0 = off
)" },
    { "fog z", R"(
Dry Output||Level of the untouched sound
-2 Octaves||Voice two octaves down
-1 Octave||Voice one octave down
+1 Octave||Voice one octave up
+2 Octaves||Voice two octaves up
Attack||Each note fades in, like a bow or an organ
LP Filter||Cuts the highs above this frequency
Detune||Chorus of the upper voices
Dry FX||What the untouched sound goes through
Filter Q||Resonance of the LP Filter
)" },
    { "semitones", R"(
Pitch||Transposition in semitones
Mix Mode||Lets the untouched sound through, see Mix
Mix||Shifted sound in the mix, when Mix Mode is on
FAV||Recalls your favourite setting
)" },
    { "ring think", R"(
Blend||Balance between the dry and the treated sound
Wave||Waveform of the carrier or of the LFO
Filter/Rate||Low-pass filter, or speed of the LFO
Fine/Depth||Fine tuning, or modulation amount
Coarse||Carrier frequency, transposition or phaser centre
Mode RM|Mode RM|Ring modulator: metallic sound
Mode UB|Mode UB|Shifts every frequency up
Mode LB|Mode LB|Shifts every frequency down
Mode Pitch Shift||Transposition with modulation
Mode Phaser||Phaser
Preset|Preset knob|Position of the PRESET knob
Preset/Tune Footswitch|!Preset / Tune footswitch|Short press: next preset. Hold 1 s: tune to your note
)" },
    { "arc", R"(
Attack||Time for the note to rise
Release||Fade-out when you damp the string
Sustain||How long the note is held, up to infinite
Voice||Harmonic the string vibrates on
Position||Place of the bow on the string
Tone||Brightness of the bowed string
Glide||Slide between two notes
Life||Light vibrato and natural drift
Buzz||Grainy bow noise near the bridge
Sensitivity||Level that starts the bow
Dry||Level of the untouched sound
Bow Level||Level of the bowed sound
Space||Reverb on the bowed sound
Output||Output level
Feedback||Amp feedback, used by the larsen preset
Bow|@BOW footswitch|The BOW footswitch of the pedal
Hold|HOLD footswitch|The note never stops, even when you damp the string
Knob Mode|-|
Distance||Bow to string: off the string = silent, 2 mm = full effect
)" },
    { "fantomine", R"(
Glide||Time to slide to each note
Range||Travel of the pitch pedal, in semitones
Tone||Pure wave on the left, reed-like on the right
Vibrato||Depth of the vibrato
Speed||Speed of the vibrato
Blend||Level of the voice next to the guitar
Octave||Octave of the voice
Octave Pedal||Position of the octave pedal
Octave Pedal Range||Octaves covered by the octave pedal
Pedal Mode||Direction of the pitch pedal
Expression||Position of the pitch pedal
Hold|HOLD|The note stays frozen
)" },
    { "freakout", R"(
Gain||Strength of the feedback
Onset||Time for the feedback to build up
Type||Harmonic that feeds back
Momentary||ON: feedback only while the footswitch is held
Dry||ON: your guitar passes under the feedback
Trigger Sensitivity||How easily a note starts the feedback
Amp Proximity||100 %: right in front of the amp
)" },
    { "synthetika", R"(
Input||Level of the guitar
Mix||Guitar on the left, whole chain on the right
Synth On|Synth|Switches the synth on
Synth Mix||Guitar / synth, before the effects
Engine||Sound of the synth
Interval 1||First added note, in semitones
Interval 2||Second added note, in semitones
Swell||Each note fades in
Hold||The note is held
Drone||The low note keeps sounding under the synth
Effect Order||Order of the last effects
Distortion Gain||Amount of distortion
Distortion Mode||Shape of the distortion
Distortion Pre / Post||Before the synth, after it, or both
Ring Mod Freq||Frequency of the ring modulator
Ring Mod Track||The frequency follows your note
Bitcrush Crush||Lower sample rate towards the right
Bitcrush Resolution||Fewer bits = rougher sound
Gated Reverb Time||Time before the reverb is cut
Reverb Bloom||Lets the reverb grow instead of cutting it
Octave -2||Voice two octaves down
Octave -1||Voice one octave down
Octave +1||Voice one octave up
Drone Sound||Texture, or the note itself
Drone Time||How long the drone lasts
Arp Pattern||Order of the notes
Arp Gate||Length of each note
Arp Swing||Delays every other note
Arp Steps||Number of steps of the pattern
Arp Step Mode||Steps taken in the chord, or intervals
Arp Rate||Speed of the arpeggiator
Arp Octaves||Range of the arpeggiator
Arp Tempo||Host: tempo of REAPER
)" },
    { "coilmines", R"(
Position||Which pickup of your guitar is replaced
Target A Bridge||Bridge pickup you hear in set A
Target A Neck||Neck pickup you hear in set A
Target B Bridge||Bridge pickup you hear in set B
Target B Neck||Neck pickup you hear in set B
Target C Bridge||Bridge pickup you hear in set C
Target C Neck||Neck pickup you hear in set C
A / B / C|Set|Set of pickups in use
Filter Strings|-|
Filter Coil|-|
Filter Electronics|-|
Filter On|-|
Voice||Voice of the pickups that have several
Morph||0 %: your pickup, 100 %: the chosen one, above: exaggerated
Magnet||Distance of the pickup to the strings
Body||Low frequencies, below 160 Hz
Chime||Brightness, above 4 kHz
Match Level||Same loudness for every pickup
Engine||2.0: current engine. 1.9: for older mixes
)" },

    // ---- modulation
    { "wackd", R"(
Depth||Width of the sweep
Delay Time||Base delay: longer = deeper chorus
Regen.||Sends the effect back into itself
Mode||Chorus or flanger
Krazy||Wack'd: wild vibrato and chirps
Output||Second output: normal, or inverted for a wide stereo
)" },
    { "small tone", R"(
Rate||Modulation speed
Depth (DIN. / DEPTH)|Depth|DIN.: light. DEPTH: full and deep
Rate tempo sync|Tempo Sync|Rate locked to the tempo of REAPER
BBD hiss||Hiss of the analog circuit
Rate ring follows LFO|-|
)" },
    { "phase 90", R"(
Speed||Speed of the sweep
Voicing (Script / Block)|Voicing|SCRIPT: soft and round. BLOCK: more marked
Tempo sync (SYNC button)|Tempo Sync|Note value locked to the tempo of REAPER
Speed ring follows LFO|-|
)" },
    { "pipeline", R"(
Rate||Speed of the vibrato
Depth||Amount of the vibrato
Mode||Shape of the modulation, or envelope of your playing
Flexi-Switch (hold = momentary)|Flexi-Switch|Holding the footswitch works only while pressed
)" },

    // ---- délais, réverbes, granulaire
    { "echoflex", R"(
Delay||Time between two repeats
Sustain||Number of repeats, runs away at the top
Volume||Level of the echo
Age||Wear of the tape
Age On|Age switch|Switches the worn tape on
Bypass|Bypass type|Trails: the repeats ring out when you switch off
Mix||100% Wet removes the dry sound
Time Source||What sets the delay time
Sync Division||Note value of the repeats
Tap Time||Time set by the taps
)" },
    { "eight echo", R"(
E.Level||Level of the effect
Mix||Centre: dry and effect both full
Feedback||Number of repeats
Time||Delay time, the range depends on the mode
Mode||Type of delay
Footswitch (hold)|!Footswitch|Short press: on / off. Hold: effect of the mode
Tap / Loop Stop|!Tap / Loop Stop|Taps the tempo. In LOOP mode: stops the loop
Twist / Loop Clear|!Twist / Loop Clear|Hold: twist. In LOOP mode: clears the loop
Carryover||The repeats ring out when the effect is switched off
Stereo Mode||Independent, wide or ping-pong repeats
Tap Division||Note value of the tapped tempo
Long Delay (x2)|Long Delay|Doubles the delay time
Direct Mute||Effect only, no dry sound
Expression||Position of the expression pedal
Exp > E.Level|Expression to E.Level|The expression pedal moves E.Level
Exp > Feedback|Expression to Feedback|The expression pedal moves Feedback
Exp > Time|Expression to Time|The expression pedal moves Time
)" },
    { "space sonar 209", R"(
Input||Input stage in use
Mic Volume|Input Volume|Level of the Mic input
From P.A. Volume|Input Volume|Level of the P.A. input
Instrument Volume|Input Volume|Level of the Inst input
Echo / Normal|Echo|Normal: nothing new goes into the echo
Echo Cancel||Cuts the echo at once
Mode Selector||Which tape heads play, with or without reverb
Bass||Lows of the echo
Treble||Highs of the echo
Reverb Volume||Level of the spring reverb
Repeat Rate||Speed of the tape: time between the repeats
Intensity||Number of repeats, runs away at the top
Echo Volume||Level of the echo
Rate Range||Normal, twice slower or twice faster repeats
Speed||Fine speed of the tape
LFO Depth||How much the LFO moves the tape speed
Condition||Wear of the tape and of the heads
Wow & Flutter||Instability of the motor
Motor Torque||How fast the tape speed follows the knob
Master||Output level
)" },
    { "timeless", R"(
Machine||Delay unit that is modelled
Note||Note value when Sync is on
Low Cut||Each repeat loses more lows
High Cut||Each repeat loses more highs
Mod||Amount of modulation
Age||Wear: hiss, fewer highs, instability
Duck||The echo steps back while you play
Drive||Level pushed into the machine
Kill Dry||Echo only, no dry sound
Head 1||First playback head
Head 2||Second playback head
Head 3||Third playback head
Head 4||Fourth playback head
Feedback Invert||Flips the polarity of each repeat
)" },
    { "holyverb", R"(
Decay||Length of the reverb
Level||Amount of reverb
Mode||Type of reverb
Pre-Delay||Gap before the reverb starts
Expression||Expression pedal, its effect depends on the mode
)" },
    { "lascaux", R"(
Attack||How fast the reverb builds up
Early Diffusion||Density of the first reflections
Late Diffusion||Density of the tail
Mod Rate||Speed of the movement in the tail
Mod Depth||Amount of movement in the tail
Bass Mult||Lows last longer or shorter than the rest
Bass Xover||Below this frequency, Bass Mult applies
High Shelf||How much faster the highs die away
High Freq||Above this frequency, High Shelf applies
Mode||Type of reverb
Color||Era of the machine
)" },
    { "freeze shimmer", R"(
DRY||Level of the untouched sound
EFFECT||Level of the frozen sound
BLEND||Amount of shimmer
RVB MIX||Amount of reverb
TIME||Length of the reverb
DELAY||Echo time, 0 = off
SPEED||Fade time of the freeze
LAYER||Number of frozen layers
VOICE||Plate, then shimmer, then strings
DEPTH||Amount of modulation in the reverb
TONE||Brightness
RATE||Speed of the modulation
GLISS||Fade between two freezes
Scene||Shimmer scene
Freeze Mode||How the footswitch freezes
Freeze (footswitch)|Freeze|Holds the sound endlessly
)" },
    { "textural", R"(
Time||Delay of the grains, or recording time
Size||Length of the grains
Overlap||Number of grains at the same time
Regen||How much comes back, or length of the tail
Pitch||Pitch of the grains, centre = unchanged
Reverse||Grains played backwards
Mode||How the sound is captured
Freeze (hold)|Freeze|Holds the sound endlessly
Time Random||Random delay times
Size Random||Random grain lengths
Overlap Random||Random density
Regen Mix||Plain delay on the left, grains on the right
Pitch Random||Thicker unison, then random intervals
Reverse Random||Grains reversed at random
Filter Cutoff||Low-pass below the centre, high-pass above
Quantize Pitch||Pitch lands on fourths, fifths and octaves
Preset Scroll Mute||Mutes while you scroll the presets with the foot
Footswitch Hold Mode||What a long press does
)" },
    { "ngate", R"(
Threshold||Below this level, the sound is cut
Soft/Hard||SOFT: natural fade. HARD: fast and tight
Instrument||Tuned for guitar or for bass
Range||How much is removed when the gate is closed
)" },
    { "hush", R"(
Reduction||Amount of noise removed
Sensitivity||Border between noise and guitar: higher removes more
Smooth||Slower fade when the sound stops
Mode||AUTO: follows the noise. HOLD: keeps the learned noise
Learn|!Learn|Hold it without playing: Hush listens to the noise
)" },
    { "chroma", R"(
Mute||Silence while you tune
Mode||One string, all the strings, or strobe
Reference A4||Frequency of the A
)" },

    // ---- racks et mixage
    { "grinder", R"(
Bypass|@front-panel switch|The BYPASS switch of the front panel
Input||Pushes the sound into the compressor
Attack||How fast it catches the peaks
Release||How fast it lets go
Output||Output level
Mix||Parallel compression
Headroom||Internal margin before saturation, 16 dB = normal
Detector HP||The lows trigger the compressor less
Detector Band Emphasis||The high mids trigger the compressor more
Audio HP||Removes the lows from the sound
Distortion||Adds harmonics
Brit Mode||All-buttons style crush
Image Link||Exact same reduction on both sides
)" },
    { "compmix", R"(
Gain||Output gain of the compressor
Peak Reduction||Amount of compression
Limit|Compress / Limit|Limit: stronger ratio
HF Emphasis||The highs trigger the compressor more
Sidechain HPF||The lows trigger the compressor less
Multiband||Four bands instead of one
Low Bypass|Low band bypass|This band is left untouched
Low Mid Bypass|Low Mid band bypass|This band is left untouched
High Mid Bypass|High Mid band bypass|This band is left untouched
High Bypass|High band bypass|This band is left untouched
)" },
    { "glued", R"(
Range||Most the compressor can turn down
Makeup||Gain after the compression
Attack||How fast it catches the peaks
Release||How fast it lets go
Low Cut||The lows trigger the compressor less
Compressor In|Compressor|Puts the compressor in or out, the rest stays on
Peak Clip||Shaves off the last peaks
External Sidechain||Triggered by channels 3 / 4
DC Block||Removes the DC offset
)" },
    { "lmix", R"(
Gain||Pushes the sound into the limiter
Ceiling||The output never goes above this level
Style||Character of the limiter
Lookahead||Time to see the peaks coming
Unity Gain||Compares at the same loudness
Delta||You only hear what the limiter removes
Attack||How fast it catches the peaks
Release||How fast it lets go
Link Transients||Left and right linked on the attacks
Link Release||Left and right linked on the way back
Transient||Keeps more of the attacks
Enhance||Adds harmonics before the limiter
Clip||Shaves the peaks before the limiter
Dither||For an export in 16 or 24 bit
)" },
    { "loudmix", R"(
Target||Loudness target of the platform
Freeze||Stops the meters
Reset|!Reset|Restarts the measurement
Pause When Stopped||No measurement while REAPER is stopped
Reset On Play||Restarts the measurement at each play
)" },
    { "breath", R"(
Mid Air||Presence, around 5 kHz
High Air||Air, above 9 kHz
Link||Mid Air and High Air move together
Trim||Output level
)" },
    { "premix", R"(
Input||Level pushed into the console
Console||Console that is modelled
Bus Mode||Track: one channel. Bus: a whole group
Transformer||Colour of the transformers
HPF||Removes the lows below this frequency
Low||Low shelf
High||High shelf
)" },
    { "tolana", R"(
Input||Recording level: more = tape compression
Bias||Under: brighter and dirtier. Over: darker
Bump||Low bump of the tape machine
Tone||Highs at playback
Wow||Slow pitch drift
Flutter||Fast pitch shimmer
Hiss||Tape noise
Age||Wear: dropouts and fewer highs
Format||Machine and tape speed
Play (bypass when off)|@PLAY button|PLAY: the tape runs. STOP: untouched sound
Noise reduction||Lowers the tape noise
Link input / output||The output follows the input the other way
)" },
    { "backdraft", R"(
Reverse length||Length of the riser
Mode||Tuned for a voice or for an instrument
Phone||Narrow band, like a telephone
Lo-fi||Grain of an old sampler
Chorus||Wider and more moving riser
Reverb||More space around the riser
Drive||Saturation that grows with the riser
Tremolo||Pulse that speeds up until the drop
)" },
    { "patina", R"(
Magnitude||Strength of the whole treatment
Noise||Level of the noise
Wobble||Pitch instability
Distort||Amount of distortion
Digital||Sample rate and bit reduction
Space||Amount of reverb
Magnetic||Level instability and dropouts
Low cut hard|Low cut slope|Slope of the low cut
High cut hard|High cut slope|Slope of the high cut
Tone mid mode|Tone mode|Tilt, or mids only
Noise type||Kind of noise
Noise routing post|Noise routing|Noise before or after the other modules
Noise follow||The noise follows the level of your playing
Noise duck||The noise steps back while you play
Wow / flutter||Slow drift on the left, fast shimmer on the right
Distort type||Kind of distortion
Rate / bits||Sample rate on the left, bits on the right
Digital cut||Filters what is above the reduced sample rate
Digital smooth||Softens the digital edges
Space decay||Length of the reverb
Space predelay||Gap before the reverb starts
Wear / flutter||Slow wear on the left, fast changes on the right
Dropouts||Holes in the tape
)" },
    { "qmix", R"(
Console Color||Colour of the console
Gain Scale||Scales the gain of every band
Used||ON: this band is part of the curve
Enabled||OFF: this band is bypassed
Shape||Type of filter
Frequency||Frequency of the band
Gain||Boost or cut
Q||Narrower towards the right
Slope||Steepness of the filter
Stereo Placement||Where the band works in the stereo image
Dynamic||The gain moves with the music
Threshold||Level where the band starts to move
Dynamics Auto||The threshold is found by itself
Attack||How fast the band moves
Release||How fast the band comes back
Dynamic Range||How far the band can move
)" }
    };

    // explication d'après la fin du nom : « Chorus On », « Delay Mix »...
    static const char* const kEndings[][2] = {
        { " on", "Switches this section on" }, { " in", "Level going into this section" },
        { " focus low", "Lowest frequency treated" }, { " focus high", "Highest frequency treated" }, { " flux", "Random movement of this section" },
        { " peak reduction", "Amount of compression of this band" }, { " limit", "Limit: stronger ratio" },
        { " solo", "You only hear this band" }, { " mute", "Silences this part" },
        { " mix", "Dry / wet balance of this section" }, { " amount", "Strength of the effect" }, { " level", "Level of this part" },
        { " depth", "Modulation amount" }, { " rate", "Speed" }, { " stereo", "Different on the left and on the right" },
        { " threshold", "Level where it starts to act" }, { " ratio", "How strongly it compresses" }, { " drive", "Amount of saturation" },
        { " attack", "How fast it catches the peaks" }, { " recovery", "How fast it lets go" }, { " makeup", "Gain after the compression" },
        { " gate", "Length of each note" }, { " swing", "Delays every other note" }, { " octaves", "Range in octaves" }, { " resonance", "Stronger peak at the cutoff" },
        { " cutoff", "Frequency of the filter" }, { " tone", "Darker on the left, brighter on the right" }, { " slope", "Steepness of the filter" } };

    // section du plugin d'abord, puis « tous les plugins », puis la fin du nom
    inline Entry find (const juce::String& plugin, const juce::String& param)
    {
        static const std::map<juce::String, Entry> table = []
        {
            std::map<juce::String, Entry> m;
            for (auto& s : kSections)
                for (auto& l : juce::StringArray::fromLines (juce::String (juce::CharPointer_UTF8 (s.text))))
                {
                    const auto c = juce::StringArray::fromTokens (l, "|", "");
                    if (c.size() < 3) continue;
                    m[juce::String (s.plugin) + "/" + c[0].trim().toLowerCase()] = { c[1].trim(), c[2].trim() };
                }
            return m;
        }();
        const auto full = param.trim().toLowerCase(), brief = full.upToFirstOccurrenceOf (" (", false, false);
        for (auto& k : { plugin + "/" + full, plugin + "/" + brief, "*/" + full, "*/" + brief })
        {
            const auto i = table.find (k);
            if (i != table.end()) return i->second;
        }
        // 509 : « PreMix Input », « QMix Band 3 Gain » ; égaliseurs : « Band 3 Gain » -> explication du module, nom inchangé
        if (plugin == "509" && brief.containsChar (' '))
            if (auto e = find (brief.upToFirstOccurrenceOf (" ", false, false), brief.fromFirstOccurrenceOf (" ", false, false)); e.hint.isNotEmpty())
                return { {}, e.name.startsWithChar ('@') ? juce::String ("Switches this module on") : e.hint };
        if (brief.startsWith ("band ") && juce::CharacterFunctions::isDigit (brief[5]))
            if (auto e = find (plugin, brief.substring (5).fromFirstOccurrenceOf (" ", false, false)); e.hint.isNotEmpty()) return { {}, e.hint };
        for (auto& e : kEndings) if (brief.endsWith (e[0])) return { {}, e[1] };
        return {};
    }
}
