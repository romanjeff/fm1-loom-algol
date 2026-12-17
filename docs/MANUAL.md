# Manual for an unofficial fork of LOOM-8

> **This is not the official LOOM-8 manual.** It describes Algol and the NM-custom (BeatNick) and JH-custom (Deep Hauser)
> builds: an unofficial fork of [LOOM-8](https://github.com/charlesvestal/fm1-loom) by Charles Vestal, changed by Jeff
> Roman with agentic AI assistance. LOOM-8 and most of this text are the work of Charles Vestal, who did not make or support these builds.
> Where the text says "LOOM-8", it means LOOM-8 as changed here. Install and repair these builds only from
> <https://romanjeff.github.io/fm1-loom-algol/>, not from LOOM-8's own site. Report problems to
> [this fork](https://github.com/romanjeff/fm1-loom-algol/issues), not to Charles Vestal.

LOOM-8 turns the M-VAVE FM-1 into a pocket groovebox: eight threads of sound on a 64-step loom. You get eight
tracks with nine engines (seven synths, a drum kit and MIDI out), a 64-step sequencer with
fourteen step tricks and parameter locks, players, twelve throws (momentary effects) per octave, a conductor that
moves the song through a progression, two send effects (the reverb includes the PlayStation's own reverbs among
its modes), a mixer, a master section, thirty-two scenes and a song.

LOOM-8 is built for one loop: write a short pattern, add a few tricks, let the conductor
play a progression, season it with throws while it plays, then put the scenes in order.

To see it played first, watch the [LOOM-8 video](https://www.youtube.com/watch?v=d84QXnfulRE).

- [Quick start](#quick-start)
- [Cheat sheet](#cheat-sheet)
- [Getting around](#getting-around)
- [Steps](#steps)
- [Recording](#recording)
- [Sounds](#sounds)
- [Players](#players)
- [Arrange, scenes and the song](#arrange-scenes-and-the-song)
- [The aux tracks](#the-aux-tracks)
- [Mix and master](#mix-and-master)
- [Saving](#saving)
- [Page by page](#page-by-page)
- [Screen reader](#screen-reader)

## Quick start

This takes you from a blank project to a jam in ten minutes. White keys are numbered 1 to 16 from the left, and
black keys 1 to 11.

1. **A beat.** Turn **ALGORITHM** until the tag line says T1 kit. Press **SEQ**. Black key 1 is the
   kick: press it, then white keys 1, 5, 9 and 13. Press black key 2 for the snare and press white keys 5 and
   13. Press black key 3 for the hat and press every other white key. Press **PLAY**.

   <img src="img/screen-beat-playing.png" width="240" alt="Steps on T1 kit, playing: kick on 1, 5, 9 and 13, snare on 5 and 13, hats between; a tick for every sound on a step, the playhead lit" title="The beat playing">
2. **A bass line.** Turn **ALGORITHM** to T2, the bass. On the Steps page, hold **SEQ** and play a low note.
   While **SEQ** is down, the keys play like a keyboard, and LOOM-8 remembers the note. Let go and press white
   keys 1, 4, 7 and 11. Hold **SEQ**, play another note, let go and press white key 14. Or tap **REC** and play
   the notes one after another: each one goes on the next step. Press **EDIT** and turn **KNOB 1** while it plays
   to hear the shape change.

   <img src="img/screen-seq-held.png" width="240" alt="Steps on T2 with SEQ held: the keys play notes, and the line above the grid says the notes a step will write" title="SEQ held on Steps"> <img src="img/screen-step-record2.png" width="240" alt="Step record on T2: the red cursor on the next step after the notes written so far; the footer says KEYS write, OCT skip or back, REC+OCT clear, REC done" title="Step record">
3. **Tricks.** Still on T2's Steps page, hold white key 7 and press **ARP**. Turn **KNOB 1** to multiply and
   **KNOB 2** to 3 for three hits. Let go. Hold white key 14, press **ARP**, turn **KNOB 1** to jump and
   **KNOB 2** to "either": the pattern starts to wander. Hold white key 1, press **ARP** and turn **KNOB 1** to
   skip trig, so step 1 plays every other pass.

   <img src="img/screen-trick.png" width="240" alt="Step 7 held with ARP: multiply 3 on the step; the knob strip shows its two trick slots and their values" title="A trick on step 7">
4. **A chord track.** Turn **ALGORITHM** to T3. Press **EDIT** and turn **PRESETS** until a pad you like
   comes up. Press **SEQ**, hold **SEQ** and hold three keys together, then let go and press white key 1. Hold
   white key 1 and press white key 8 so the chord lasts half the bar; a bar under the cells shows how far it
   reaches. Hold **SEQ** and three keys a little higher, let go and press white key 9. The cells name the
   chords.

   <img src="img/screen-chords.png" width="240" alt="Steps on T3: a C chord on step 1 and a D minor on step 9, each named in its cell, with a bar under the steps they last" title="Two chords">
5. **The conductor.** Turn **ALGORITHM** to COND (the conductor). Press **EDIT**: the key is C major, and every
   melodic track follows it. While it plays, play an F, then a G, then a C: everything moves with you, in the
   scale. Press **SEQ**, turn **SELECT** to the Bar page and press black key 4 so that a step is a beat. Back on
   Steps, hold **SEQ** and play a chord, let go and press a step, and so on: four steps make one bar of the
   progression. Or let T3's chords lead: press **EDIT**, turn **SELECT** to Follow and press black key 3. A track
   can also take its pitches from the chord itself: press its **SEL** and set FOLLOWS CONDUCTOR to **harmony** (the
   nearest chord tone to each note) or **ch. deg** (the note's scale degree picks the chord tone).

   <img src="img/screen-conductor.png" width="240" alt="The conductor&#x27;s Engine page: C major, degree 0, the chord it hears (C E G), the tracks that follow lit; knobs key, scale, link" title="The conductor"> <img src="img/screen-conductor-follow.png" width="240" alt="The conductor&#x27;s Follow page: chords from T3, its box in its colour among the tracks that follow; T3&#x27;s notes set the chord" title="Chords from a track">
6. **Throws.** Press **FX** and turn **SELECT** to its last page, Throws. Hold a low key: F3 mutes the
   drums, G3 stutters them, A3 repeats, B3 echoes, C4 builds, D4 plays four on the floor and E4 jumbles them. A
   high key does the same to the melodic tracks. Let go and the pattern comes back.

   <img src="img/screen-throws.png" width="240" alt="The throws&#x27; page: the two octaves of the keyboard, drums below and melodic above, with the effect held lit" title="Throws">
7. **A scene.** Press **HOME** until Arrange shows (HOME's page 2). White key 1 is the scene that is playing. Press white key 2 to make a copy. Now
   change something: mute the drums with black key 1 on Arrange, or go to T2's Steps and turn **KNOB 1** to
   P2 for a new pattern. Press white keys 1 and 2 in turn. While it plays, each scene waits for the next bar;
   press its key again to switch at once.

   <img src="img/screen-arrange.png" width="240" alt="Arrange: each track&#x27;s pattern with its playhead, scene 2 playing; knobs tempo, groove, amount, the track's pattern" title="Arrange">
8. **Save.** Press **SAVE**.

Where to go from here: hold a step to see its velocity, length, chance and pitch. Hold a step and press **EDIT**
to lock a knob on it. Press **ARP** on T2 and turn **KNOB 1** to arp. Press **GLO**, turn **SELECT** to Master out
and turn **KNOB 4** (the pump) while it plays. Hold any button for a second and a card explains it.

## Cheat sheet

### The words

- **Track** (T1 to T8): one sound and its patterns. After T8 come the aux tracks: COND (the conductor), THROW (the
  throws), FX I and FX II.
- **Pattern** (P1 to P8): a track's steps, up to 64 of them in four bars. Each track has eight patterns.
- **Step**: one cell of a pattern. It holds up to four notes (on a drum track, any of the eleven sounds), two
  tricks, a chance and parameter locks.
- **Trick**: something a step does as it plays, such as pulse, hold, multiply, flam or jump. There are fifteen.
  Hold a step and press ARP to give it two.
- **Lock**: a knob value that a step sets as it plays.
- **Scene** (S1 to S32): which pattern each track plays, plus the mutes (a kit's individual sounds too) and the
  conductor's key.
- **Song**: a chain of scenes, each played for a number of bars.
- **Engine**: the way a track makes its sound. There are seven synths (knit, rayon, jacquard, bellows, cane, voile
  and acid) and the kit, a drum synth whose keys can also play samples.
- **Preset**: a sound to load. 67 come with LOOM-8, from seven to fourteen for each engine, and 16 are your own.
- **Player**: what the keys do on a track: arp, strum, hold or random.
- **Conductor**: the aux track that moves the other tracks through a key and scale, either from its own chords
  or from a track's notes.
- **Throw**: a momentary effect on the drums or the melodic tracks, played from a key on FX's Throws page.
- **Groove**: a timing and velocity feel. The project picks the type, and each track sets how much it gets.
- **Pump**: the mix (everything but the drums) ducks on each kick and swells back (set on Master out). A track's
  pump LFO does the same to that one track.

### How do I…

White keys are numbered from the left, 1 to 16, and black keys the same way, 1 to 11. "Hold **HOME** and
press…" means keep **HOME** down while you press the next thing.

| How do I… | Do this |
| --- | --- |
| pick a track | Turn **ALGORITHM** on any page. |
| write a beat | Press **SEQ**. On a drum track, black key 1 is the kick: press it, then white keys 1, 5, 9 and 13. Black key 2 is the snare. <!-- hint: press SEQ; black 1; white 1,5,9,13 --> |
| write a note | On Steps, hold **SEQ** and play the note. Let go and press a white key: the note goes on that step. <!-- hint: hold SEQ; white 3 --> |
| write a chord | On Steps, hold **SEQ** and hold the notes together. Let go and press a step. <!-- hint: hold SEQ; white 3,5,7 --> |
| pick a drum sound | On a drum track's Steps page or its **EDIT** pages, press its black key, or hold **SEQ** and press any key. <!-- hint: press SEQ; black 1 --> |
| see a step | On Steps, hold its white key. The knobs show its velocity, length, chance and pitch. <!-- hint: white 5 --> |
| make a note longer | Hold its step and press a later white key. A bar under the cells shows how far a note reaches. <!-- hint: white 1,5 --> |
| nudge a step | Hold its step and press **OCT−** or **OCT+**. <!-- hint: press OCT−, OCT+; white 5 --> |
| copy and paste | On Steps, press **SEL** and pick COPY PATTERN or COPY BAR. Where you want it, pick PASTE PATTERN or PASTE BAR (PASTE LOCKS ONLY pastes just the locks). For one step, hold it, press **SEL** and pick COPY STEP; then hold another step, press **SEL** and pick PASTE STEP. |
| make a pattern twice as long | On Steps, press **SEL** and pick DOUBLE PATTERN. The pattern plays itself twice, so you can vary the second half. |
| change a step's note | Hold its step and turn **KNOB 4**. This works on a drum step too: its hits play higher or lower. <!-- hint: turn KNOB 4; white 5 --> |
| put a second sound on a drum step | Hold the step and press the sound's black key. <!-- hint: black 2; white 5 --> |
| take one note off a step | Hold the step, press **SEL**, pick the note and press **SEL**. <!-- hint: press SEL; white 5 --> |
| change a step's chord | Hold the step and tap **SEQ**, then play the chord (you can let go of the step). Tap **SEQ** again when you're done. <!-- hint: press SEQ; white 5 --> |
| add a trick | Hold the step and press **ARP**. **KNOB 1** picks the first trick (pulse, hold, multiply, velocity, ramp up, ramp down, random, glide, bend, tonality, jump, skip lock, skip trick, skip trigger, flam) and **KNOB 2** sets its value. **KNOB 3** and **KNOB 4** do the same for the second trick. Turn a trick back to "-" to remove it. <!-- hint: press ARP; turn KNOB 1, KNOB 2; white 5 --> |
| set a skip's pattern | Keep turning its value past "random". The same cycles come round again, first as "not on the last pass", then as "only the first". |
| give a step a chance | Hold the step and turn **KNOB 3**. Past 99 %, the A:B cycles come next. <!-- hint: turn KNOB 3; white 5 --> |
| give one drum sound a chance or a trick | On a drum track, each sound on a step has its own chance and tricks. Hold the step, turn **PRESETS** to the sound (the header names it), then turn **KNOB 3** or press **ARP**. The step's other sounds keep theirs. <!-- hint: turn PRESETS, KNOB 3; white 5 --> |
| lock a knob on a step | Hold the step, press **EDIT**, **ENV**, **FX** or **LFO**, and turn a knob. To clear a lock, hold **SEL** and turn that knob. The step's **SEL** list also has CLEAR LOCKS. <!-- hint: press EDIT; turn KNOB 1; white 5 --> |
| clear a knob's automation | Hold **SEL** and turn the knob. This clears its motion and locks in the pattern (or, with steps held, only theirs). <!-- hint: hold SEL; turn KNOB 1 --> |
| see the next bar | Press **OCT+** on Steps. (While **SEQ** is held, **PRESETS** sets the track's sound, so you can try notes before you write them; the keys play at the octave **OCT** set on the sound pages.) <!-- hint: press OCT+ --> |
| move a whole pattern an octave | On Steps, hold **SEQ** and press **OCT−** or **OCT+**. Hold **HOME** and press **REC** to undo it. <!-- hint: hold SEQ; press OCT+ --> |
| transpose a pattern, or rotate it | On Steps, press **SEL** and pick SHIFT NOTES (semitones) or ROTATE (steps). Turn **ALGORITHM** for how far, such as +4 or L2, and press **SEL**. |
| play one bar of a long pattern, or jump about in it | Press **SEQ** and turn **SELECT** to the Bar page. Hold **SEQ** and press black key 1 to 4 to jump to that bar. Hold two of them to loop those bars, or tap one twice to loop that bar. <!-- hint: hold SEQ; black 1,2,3,4 --> |
| set the track scale | On Steps, turn **KNOB 3**. Or, on the Bar page of a synth track, press a black key: 1, 2, 3, 4, 5, 6, 8, 16 sixteenths a step, or black key 9 for half a sixteenth. <!-- hint: turn KNOB 3 --> |
| change the pattern | On Steps, turn **KNOB 1**. While it plays, the new pattern comes in at the next bar line. Until then, the knob reads NEXT 1>2 and the tag line says "next P2". |
| change the sound | Press **EDIT** and turn **PRESETS** to step through the engine's own sounds. A name like "BASS 3/11" tells you what the sound is for and where you are in the list. **SEL** changes the engine. |
| edit a drum sound | On a drum track, press **EDIT** and press the sound's black key. The knobs are the model's own four. Turn **SELECT** for the model, random, pan and volume. Its **SEL** list has the play mode. <!-- hint: press EDIT; black 1 --> |
| shape one drum | On a drum track, press **ENV** and press the drum's black key to get its own attack, hold, decay and lag. Turn **SELECT** for its filter: **PRESETS** picks low-pass, high-pass or band-pass, and the knobs set cutoff, resonance, envelope and drive. <!-- hint: press ENV; black 1 --> |
| play a sample | On a drum track, set a key's model to sample. The sample knob picks the sample. |
| put the factory sounds back | Open <https://romanjeff.github.io/fm1-loom-algol/> in Chrome or Edge with the FM-1 connected by USB, press **Find my FM-1**, then **Repair sounds**. Don't use LOOM-8's own samples page: it has other sounds. (LOOM-8 no longer plays samples of your own.) |
| change the filter | Press **ENV** and turn **SELECT** to Filter. **PRESETS** changes the filter type. |
| give a sound some character | Press **FX** for the Character page. **PRESETS** changes the type (drive, fold, crush, tilt, tape, sampler), and the knobs set its amount, tone and mix. |
| use the effects | Press **FX** and turn **SELECT** to Sends, the track's sends. Keep turning to reach FX I and FX II, where **PRESETS** picks the effect. |
| play | Press **PLAY**: every track starts from step 1. On Steps or Bar, hold **SEQ** and press **PLAY** to start from the bar on screen. |
| record live | Hold **REC** and press **PLAY**. Recording starts from step 1 straight away (after the count-in, if you set one). With COUNT on "on note", nothing moves until you play: your first note lands on step 1. |
| record while playing | While it plays, hold **REC** and play: it records for as long as you hold **REC**. Hold **REC** and press **PLAY** to keep recording on. |
| record a knob's motion | While it plays, on a sound page, hold **REC** and turn the knob. The motion is recorded for as long as you hold **REC**. |
| set the click, count-in, quantise | While stopped, hold **REC** and turn the knobs: CLICK, COUNT, QUANT and MODE (overdub or replace). |
| record step by step | While stopped, on Steps, tap **REC**. The red cursor starts after the last note. Each key (or chord) you play is written there, and the cursor moves on. **OCT+** skips a step and **OCT−** goes back. Hold **REC** and press **OCT+** to clear a step and move on, or **OCT−** to go back and clear one. Tap **REC** again to finish. |
| undo | Hold **HOME** and press **REC**. Hold **HOME** and press **PLAY** to redo. |
| set the tempo | On **HOME**'s page 1, turn **KNOB 4** (on Arrange, **KNOB 1**). Hold **HOME** while you turn it for tenths. On any page, you can also hold **HOME** and turn **SELECT**. |
| use a throw | Press **FX** and turn **SELECT** to Throws. Hold a key: the lower octave works on the drums and the upper octave on the melodic tracks. Hold **REC** while it plays to record throws into the THROW track. <!-- hint: press FX; turn SELECT; white 1-16 --> |
| make a new scene | On Arrange (**HOME**, then **SELECT** to it), press an empty white key. It becomes a copy of the scene that is playing. **OCT+** puts scenes 17 to 32 on the white keys. <!-- hint: press HOME; turn SELECT; white 2 --> |
| switch scenes while playing | On Arrange, press the scene's white key, and it starts at the next bar. Press it again to switch at once. To wait for the end of T1's pattern instead, set SCENES SWITCH in the **SEL** list to "pattern end". <!-- hint: press HOME; turn SELECT; white 2 --> |
| mute a track | On Arrange or Mix, press its black key. On Mix, hold it to solo the track for as long as you hold it. <!-- hint: black 1 --> |
| mute one drum sound in a scene | On Arrange, hold the kit track's black key and press white keys 1 to 11. <!-- hint: black 1; white 1-11 --> |
| make the whole mix pump with the kick | Press **GLO**, turn **SELECT** to Master out and turn **KNOB 4** (pump). **SEL** picks what drives it and how fast it swells back. <!-- hint: press GLO; turn SELECT, KNOB 4 --> |
| solo a track | On Mix, hold its black key (hold several to solo them together). Let go and the mutes come back. Tap it twice and the solo stays when you let go (also on other pages); tap any track's black key on Mix to end it. <!-- hint: black 1 --> |
| sweep a few tracks together | Press **GLO** and turn **SELECT** to LFO, the shared LFO. The black keys pick the tracks, and **KNOB 4** picks what it moves. <!-- hint: press GLO; turn SELECT, KNOB 4; black 1,2,3 --> |
| play a progression | Turn **ALGORITHM** to COND (the conductor). Press **EDIT** and play a chord: it moves the tracks that follow. Press **SEQ** and press a step to put the chord on it. Set the scale to 4 on the Bar page so that a step is a beat. <!-- hint: turn ALGORITHM; press EDIT; white 1,3,5 --> |
| let a track lead the chords | On COND, press **EDIT** and turn **SELECT** to Follow. Press the track's black key, and its notes set the chord for the others (use a chord part or a bass line). Press the same key again to turn it off. <!-- hint: press EDIT; turn SELECT; black 3 --> |
| harmonize a track to the chords | On COND, press **EDIT** and turn **SELECT** to Follow if a track leads (or play chords on COND's keys). Press that track's **SEL** and set FOLLOWS CONDUCTOR to harmony: each of its notes snaps to the nearest tone of the chord the conductor plays. **ch. deg** takes the note's place in the scale to pick a chord tone instead. <!-- hint: press EDIT; press SEL; turn ALGORITHM --> |
| get new sounds for the band | Press **HOME**, press **SEL** and pick RANDOMIZE PRESETS: T2 to T8 each get a random preset for their part. Press **SEL** for yes. |
| save | LOOM-8 saves by itself when it is stopped and quiet. **SAVE** saves at once. Hold **SAVE** and press white key 1 to 3 to save to that slot. <!-- hint: press SAVE --> |
| keep a sound | On a sound page, hold **SAVE** and press a white key. The sound becomes that user preset. <!-- hint: hold SAVE; white 1 --> |
| load a project | Press **HOME** and press **SEL**. On LOAD PROJECT, turn **ALGORITHM** to pick the slot, then press **SEL**. NEW PROJECT starts an empty project in a free slot, with its sounds picked at random (new ones, as RANDOMIZE PRESETS gives). <!-- hint: press HOME, SEL; turn ALGORITHM --> |
| listen on Bluetooth headphones | Put them in pairing mode. Press **GLO**, turn **SELECT** to Setup and press **SEL**. Turn **SELECT** to AUDIO DEVICE and press **SEL**. Turn **SELECT** to the headphones and press **SEL**. |

### The buttons

| Control | What it does |
| --- | --- |
| **PLAY** | Starts and stops. Every track starts from step 1 (with **SEQ** held on Steps or Bar: from the bar on screen, each track where it would be then). If you change a track's scale or length, it stays in phase with the rest. On the Song page, it plays the song from the selected slot. With **REC** held, it starts live recording. |
| **REC** | While playing, hold it to record for as long as you hold it. While stopped, tap it to arm step record. Hold it while playing on a sound page to record the knobs you turn. Hold it while stopped (or on Steps) and the knobs become the record settings (click, count-in, quantise, mode). |
| **SEL** | Opens a list of this page's settings and actions. With a step held, it lists the step's notes. When LOOM-8 asks a question, **SEL** means yes. |
| **HOME** | Opens page 1: the mode, key, scale and tempo. Press it again for Arrange, and again for the Song page. From another button, it opens the HOME page you used last. Hold it as a shift key for buttons and knobs: undo and redo, fine tempo, and the scenes on **PRESETS**. When LOOM-8 asks a question, **HOME** means no. |
| **SEQ** | Opens Steps; page 2 is Bar, and pages 3 and 4 are Arrange and Song, as on **HOME**. Hold it on Steps and the keys play the track and set what a step writes (**PRESETS** sets the track's sound, and **OCT** moves the whole pattern an octave). Hold it on Bar and black keys 1 to 4 jump to a bar or loop bars. Hold it on Steps or Bar and press **PLAY** to start from the bar on screen. |
| **EDIT** | Opens Engine. The knit, rayon and acid engines have Sub second, with the engine's second set of knobs. Then come Octave Range and Poly Config, the last two pages on every synth track. On a drum track, page 2 holds the key's model, random, pan and volume, and page 3 its sends. On the conductor, the pages are its key, the routing and Follow. |
| **ENV** | Opens Envelope (on a drum track: lag, attack, random, length), then Filter, then the filter's envelope. |
| **FX** | Opens Character, the track's own effect. Next come Sends, the track's sends to FX I and FX II, and then FX I and FX II, the two effects. |
| **LFO** | Opens LFO. Page 2 has the type's fourth and fifth knobs. |
| **ARP** | Opens Players. With the arp, page 2 has its second set of knobs and page 3 is hold. With Euclid or Stars, pages 2 and 3 are the generator's. |
| **GLO** | Opens Mix. Turn **SELECT** for Master EQ, Master color, Master out, LFO (the shared LFO) and Setup. |
| **SAVE** | Saves. Hold it and press a white key to save to a slot, or to keep a sound. |
| **OCT−** / **OCT+** | Move the keys an octave. On Steps, they show the bar before or after (with **SEQ** held, they move the pattern an octave), and with a step held, they nudge it. In step record, they move the cursor. On Arrange and Song, they put scenes 1 to 16 or 17 to 32 on the white keys. |
| **SELECT** | Turns to a button's next page. In a list, it moves up and down. |
| **ALGORITHM** | Picks the track. In a list, it changes the row's value. |
| **PRESETS** | Steps to the next item of whatever the page shows: a preset, a drum key, an effect, a pattern, a drum sound, a scene. |
| **KNOB 1–4** | Set the four values at the bottom of the screen. |

Hold any button for a second, and a card explains it. The two lines at the bottom of the screen always say
what each control does on the page you're on.

## Getting around

### The screen

From top to bottom, the screen has five parts.

<img src="img/screen-beat.png" width="240" alt="The Steps page stopped: the header with the page and tempo, the line of what a step press writes and the bars, the 16 cells, the tag line, the knob strip and the two hint lines" title="The Steps page">

- **The header** shows the page's button and name, then the tempo with the battery beside it. The battery turns
  red when it is low and shows a bolt while a computer powers the FM-1. A red dot appears while you record, and
  "unsaved" when the project has unsaved changes. On a track's pages, the track's pill comes first, with a small
  meter before it that shows what the track is playing right now, so you can tell its notes from the other
  tracks'. Messages and questions cover the header for a moment.
- **The middle** is the page itself.
- **The tag line** says where you are: the track and its engine, the pattern and the scene, such as
  "T3 knit › P2 › S1". The dots on the right show which of the button's pages you're on.
- **The knob strip** shows the names and values of the four knobs, each with a bar in the track's colour. The
  knob you just turned shows in the text colour.
- **The two bottom lines** say what the encoders and the keys do here.

The screen comes in three themes, which you pick with Setup's THEME knob: **tape deck**, warm brown-black with
cream text; **blueprint**, deep blue with white lines (the one a new FM-1 starts with); and **b/w**, black with white text and red. In every theme,
each instrument track has its own colour. In b/w they are T1 pink, T2 teal, T3 yellow, T4 blue, T5 orange,
T6 green, T7 violet and T8 tan; in tape deck T1 mustard, T2 rust, T3 olive, T4 teal, T5 blue, T6 plum, T7 tan and
T8 sage. Steps with notes show in the track's colour, dimmed. Whatever is sounding right now
shows in the track's colour at full brightness: the step playing, the scene playing, a meter. On Arrange and Mix
every track keeps its colour, so you can tell them apart at a glance. Cream (or white) outlines show what you are
touching: the held step, the cursor, the knob you turned. Red is used only for recording and for locks.

### Messages

Short messages cover the header for a moment. **i** is news, **✓** means something is done, an arrow is an undo
or redo, **?** on red is a question waiting for you to press **SEL** or **HOME**, and **!** means LOOM-8 couldn't
do something and tells you why.

<img src="img/screen-card.png" width="240" alt="SEQ held alone for a second: a card explaining the Steps page; let go and nothing changes" title="A help card">

### The tracks

Turn **ALGORITHM** to pick a track: T1 to T8, then COND (the conductor) and THROW (the throws). On Mix, it
steps through the mixer strips instead: T1 to T8, then FX I and FX II, the effect returns. On the Engine, Poly Config,
Envelope, Filter, LFO and Players pages, the keys play the track you picked. On a drum track, the black keys are
the eleven drum keys, and the white keys play them too. On FX I and FX II, the keys play the instrument track you
picked last, so you can hear the effect.

### The lights

**PLAY** is green while playing and red while recording. **REC** lights while recording or armed. **SAVE**
lights when there is something to save. The current page's button is lit. On Steps, the steps with notes glow and
the step playing is bright. On Arrange, the scenes in use glow and the one playing is bright. On Arrange and Mix, a
track's black key is lit while the track plays: bright for the selected track, and dark while it is muted. With
Setup's LIGHTS on, the other buttons glow too.

## Steps

Press **SEQ**. The main band shows one bar of the pattern as 16 cells, and the 16 white keys are those cells. The
top line shows what a key press writes: on a drum track, the sound shown; on a synth track, the remembered notes,
which are the last keys you held together on a play page; on the THROW track, the last effect you played. The four
squares on the right are the bars. **OCT−** and **OCT+** show the previous or next bar.

<img src="img/screen-step-held.png" width="240" alt="Step 13 held on T1: its velocity, length, chance and pitch on the knobs; the footer offers more pages, its sounds, the tricks and the lock pages" title="A step held">

- **Hold SEQ and play keys** to choose what a step writes. The keys play the track, and the keys you hold
  together become the remembered notes (a chord). On a drum track, the key you play becomes the sound shown.
  While **SEQ** is down, **OCT−** and **OCT+** shift the keys' octave, and on a synth track **PRESETS** steps
  through the track's sounds, so you can try the notes before you write them. When you let go of **SEQ**,
  nothing else changes.
- **Tap a white key** to put the remembered notes on that step, or to clear the step.
- **Hold a white key** to see the step. If you hold it longer than a tap, the step stays as it is. **KNOB 1** sets
  its velocity. **KNOB 2** sets its length in steps. **KNOB 3** sets its chance: always, a percentage, then the A:B
  cycles, which play on the A-th of every B passes. On a drum track, the velocity, the chance and the tricks are
  the sound shown's, since each sound on a step has its own (the header names the sound). Pick the sound with
  its black key before you hold the step, or turn **PRESETS** while you hold it to go through the step's sounds.
  **KNOB 4** sets its pitch. On a synth
  track its notes move by semitones, a chord all together. On a drum track the step's hits play up to 24 semitones
  from their key's pitch. This is the step's own note, separate from the key's pitch knob and its locks. **OCT−**
  and **OCT+** nudge the step earlier or later.
- **Hold a step and tap a later white key** to stretch its note to that step (the length is set when you let
  go of that key). **KNOB 2** takes it further, up
  to the pattern's whole length: in quarter steps up to 16 steps, then in whole steps. A note held past the end of
  the pattern wraps around to the start. The bar under the cells shows how far the note reaches, with an arrow
  where it carries on into another bar or comes in from one.
- **Hold several steps** to edit them all at once: hold one, then press the others. Turn a knob, press a black
  key, or open a lock page or the tricks, and every held step changes. Each knob moves each step from its own
  value; the knob strip shows the first step's. Holding two steps and letting go without editing anything is the
  stretch above, so to edit a pair, turn a knob before you let go. A step earlier than the first, or a third
  step, is always added to the steps held.
- **Hold a step and press a black key** on a drum track to put that sound on the step, or take it off (on
  several steps held: on all of them, or off all of them).
- **Hold a step and press SEL** for a list of its notes. Pick one and press **SEL** to remove it. The list also
  has COPY STEP. Then hold another step (or several), and its list has PASTE STEP, which pastes the notes and
  locks, and PASTE LOCKS ONLY, which pastes just the locks onto the notes already there.
- **Hold a step and press ARP** for its tricks (below).
- **Hold a step and tap SEQ** to play its chord in (on a melodic track). The screen shows the keys with the
  step's notes lit. The keys you play together become the step's notes, replacing what it held; its length,
  tricks and locks stay. You can let go of the step: it stays in this mode until you tap **SEQ** again.
  Meanwhile, **OCT−** and **OCT+** move the keys' octave.

### Tricks

Hold a step and press **ARP**. The knob strip shows the step's two tricks: **KNOB 1** picks the first trick and
**KNOB 2** sets its value, and **KNOB 3** and **KNOB 4** do the same for the second. Turn a trick back to "-" to
remove it. If you hold several steps, each turn changes them all the same way. Let go of the steps when you are
done.

On a drum track, the tricks belong to each sound on the step, like its chance: the sound shown's are on the knobs.
Flam the snare and the kick on the same step still hits once; multiply the hat in fours while the snare flams. On
an empty drum step, the tricks are the step's own (a jump works there), and a sound you add later plays them. A
sound you take off a step loses its own velocity, chance and tricks there, so when you put it back, or record it
again, it starts plain.

<img src="img/screen-component.png" width="240" alt="Step 7 held on T1 kit with ARP, the hat shown: multiply 3 on the hat; the hat&#x27;s steps lit, the step&#x27;s M at its bottom right" title="A trick on a kit&#x27;s sound">

| # | Trick | Values: 1 to 9, then random |
| --- | --- | --- |
| 1 | pulse: plays the step again on the next steps | 1 to 9 times |
| 2 | hold: keeps the note over the next steps | 1 to 9 steps |
| 3 | multiply: retriggers the step | 1 to 9 hits |
| 4 | velocity | 4, 8, 16, 32, 64, 100, 112, 127, 0 |
| 5 | ramp up: the note climbs the scale each pass | 2 to 6 steps over one octave, then over three |
| 6 | ramp down | the same |
| 7 | random: a different note of the scale each pass | the same |
| 8 | glide: slides into the note | 10 % to 80 %, then off |
| 9 | bend | down-up, up-down, bumps, springs, fades, random 1 and 2 |
| 10 | tonality: how the step follows the conductor | ignore, transpose only, octave up, fifth up, third up, chromatic up, chromatic down, quantize 33 %, 66 %, 100 % |
| 11 | jump: moves the playhead | to step 1, 5, 9, 13, forward, back, either, stay, align |
| 12 | skip lock: the locks play every Nth pass | a cycle of 1 to 9 |
| 13 | skip trick: the other trick plays every Nth pass | a cycle of 1 to 9 |
| 14 | skip trigger: the step plays every Nth pass | a cycle of 1 to 9 |
| 15 | flam: a soft grace hit, then the step's own a moment later | 1 to 9 32nds of a step apart |

A step whose tonality is **ignore** follows nothing: the conductor's chord, harmony's included, leaves its
notes as they are. For the three skips, the value continues past random: the same cycles come round again, first playing every pass
but the last, then playing only the first. A new trick starts at its default: pulse and hold 4, multiply 2,
velocity 64, the ramps and random 4, glide 40 %, bend down-up, tonality fifth up, jump forward, the skips a
cycle of 2, and flam 4 32nds.

Pulse and hold keep time. The playhead keeps moving, the steps they cover give way to them, and the track carries
on where it would have been. On a drum track, only the sound with the trick gives way. The other sounds play
their steps as written, so a pulsed kick does not stop the hats.

On a drum track, a sound's chance and skip trigger decide whether that sound plays; the others on the step play by
their own. A few tricks move the whole track, so on a drum track they happen when their sound plays: a jump moves
the playhead, a bend bends the whole kit, and a skip lock skips the step's locks. Ramp up, ramp down, random,
glide and tonality change notes, so they do nothing on a drum track. A project saved before each sound had its own
keeps a drum step's chance and tricks on all its sounds together, until you give one of them its own.

A step's chance and its skip trigger decide whether the step happens at all. When it doesn't, its tricks don't
happen either, and that includes a jump: a jump with a 25 % chance jumps about one time in four. A jump back, or
stay, starts a new pass, so the A:B cycles, the skips and the ramps keep counting inside the loop it makes.

A cell shows its note, two notes one above the other, or the first note and how many more there are ("+2"). A
chord shows its name with its bass note underneath. If the name is too long for the cell, it is shortened (CM7
for maj7, C+ for aug, Co for dim, Cs2 and Cs4 for the sus chords). If it is still too long (C#M7, Ebm7), the root
goes above its quality. An effect on the throw track shows three letters (PAN) above its group (drm or mel). On a
drum track, every sound on the step has a tick, and the tick of the sound shown is bright, so you can see the
whole beat while you edit one sound. A bar along the bottom of the cells shows how far a long note reaches; an
arrow at the end of the bar means it carries on. The tricks' letters sit at the bottom right, a percent sign marks
a chance, and a red dot marks locks. On a drum step, the percent sign means any of its sounds has a chance, and the
letters are the sound shown's tricks, or another sound's when it has none.

### Locks

Hold a step and press **EDIT**, **ENV**, **FX** or **LFO**. The knob strip becomes that module's four knobs for
the held step. Turn **SELECT** for the module's other pages: **ENV** has the envelope, the filter and the filter
envelope, and **FX** has the character and the sends. A knob shows "–" when the step has no lock on it, and locked
values show in red. Turn a knob to lock its value on the step, and let go of the step to go back. A lock lasts
until the next step that plays without one; that step plays the knob's own value again.

To clear locks, hold **SEL** and turn a knob. This clears that knob's locks on the held steps, or, with no step
held, its motion and locks in the whole pattern. The held step's **SEL** list has CLEAR LOCKS, which clears all of
its locks (a drum step's pitch stays). While recording, any knob you turn writes locks on the steps as they play.
The Bar page's SHAPE knob turns a track's locks into a line: each lock holds until the next one and moves toward
it.

<img src="img/screen-lock.png" width="240" alt="Step 1 held with ENV&#x27;s filter page: the cutoff locked at 330 Hz in red; the other knobs show a dash, unlocked" title="A lock">

### The Steps knobs and the Bar page

With no step held, **KNOB 1** picks the pattern (P1 to P8), **KNOB 2** sets the length in steps, **KNOB 3** the
track scale (how many sixteenths a step takes, from 1/2 to 16) and **KNOB 4** the track's groove amount.

<img src="img/screen-list.png" width="240" alt="SEL on Steps: the pattern's actions (copy to empty, copy, clear, rotate, double), then the bar's (copy, clear, duplicate)" title="The Steps list">

Turn **SELECT** for the Bar page. Its knobs are quantise for live recording, the note length of new steps (as a
percentage of a step), the groove amount and the shape. The keys write steps just as on Steps: hold a step for its
knobs, tricks and locks, and on a kit the black keys pick and place its sounds. The box of the bar the keys write
to is outlined, and **OCT-** and **OCT+** move it. On a synth track, the black keys set the track scale: black keys
1 to 8 give 1, 2, 3, 4, 5, 6, 8 and 16 sixteenths a step, and black key 9 gives half a sixteenth.

Press **SEL** on either page for the actions. The pattern's come first, then the bar's, then the two pages'
knobs. A row with a ▸ is a choice: **ALGORITHM** picks it and **SEL** does it.

- **COPY TO EMPTY** copies the pattern, with its locks, motion and loop, into the track's first empty pattern (the
  row shows which, such as P3) and switches the track to it, in the scene playing. While playing, it comes in at the
  next bar. This is how you make a variation: press an empty scene key on **HOME** (the new scene plays the same
  patterns), then COPY TO EMPTY on the tracks you want to change. The scene you started from keeps the original.
  Undo puts the scene back on the original.
- **COPY PATTERN** copies it, and **PASTE** (pattern, or locks only) pastes it where you want it. The copy is read
  when you paste, and a kit's steps paste only onto a kit.
- **CLEAR**: notes, locks, or notes and locks.
- **ROTATE** moves every step (its notes and locks) along: **ALGORITHM** sets how far, from L16 (16 steps to the
  left) to R16, and **SEL** does it. **SHIFT NOTES** moves every note up or down, from -24 to +24 semitones (on a
  kit or THROW it isn't there). Both keep the amount you set, and the list reopens on the row you used, so doing it
  again is **SEL**, **SEL**.
- **DOUBLE PATTERN**: it becomes twice as long and plays itself twice, locks included. A 16-step pattern becomes
  32, so you can vary its second half.
- For the bar shown: **COPY BAR**, **PASTE** (the bar, or locks only), **CLEAR BAR** (its notes and locks) and
  **DUPLICATE BAR** (into the next one).

Every list opens on the row you used last, until you switch the FM-1 off.

On the Bar page, hold **SEQ** and press black keys 1 to 4, which stand for the pattern's bars. Press one key to
jump to that bar at the next bar line and play on from there; any loop you had is released. Hold two keys to loop
that range of bars, or tap one key twice to loop that bar. The loop is saved with the pattern, per track and per
pattern. Only the loop plays, so a bar you are editing comes round straight away. A bar under the boxes marks the
loop, and a small bracket marks a jump waiting for its bar line. Arrange draws the loop bright inside the
pattern's line, with the playhead repeating inside it. While stopped, the keys set the loop immediately. (On the
other pages, holding SEQ still picks the notes a step writes.)

### Weave

The weave is gone (since 2026-11-04: its room went to the sound engines). A project that used it loads and plays
every track as written, unwoven; its weaves stay in the project, untouched, through every save.

## Recording

- **Live recording**: hold **REC** and press **PLAY**. Every track starts from step 1, and recording starts at
  once (after the count-in, if you set one). The keys write steps as you play, quantised by QUANT, and chords land
  together on one step. Press **PLAY** to stop. With COUNT on "on note", the header shows "Play a note" and nothing
  moves until you play: that note lands on step 1 and everything runs from there.
- **While playing**: hold **REC** and play. It records only while you hold **REC**. Hold **REC** and press
  **PLAY** to keep it on; press **REC** again to turn it off.
- **Motion**: while recording, any knob you turn on a sound page (Engine, Envelope, Filter, Character, Sends,
  LFO ...) is written onto the steps as locks as they play, and so is a knob of the arp, strum or random on Players
  (a generator's knobs are not, nor anything on a machine scene's tracks 1 to 4). To punch it in, hold **REC** while
  it plays and turn the knob. It records while you hold **REC**, and the keys record too.
- **Chords on the conductor**: turn **ALGORITHM** to COND and record the same way. Each chord lands on the
  nearest step, and a new chord replaces the one that was there. Set the conductor's scale to 4 on the Bar page,
  so that a step is a beat.
- **Record settings**: while stopped (or on Steps and Bar), hold **REC** and turn the knobs: CLICK (off, while
  recording, on), COUNT (a count-in of off, 1 or 2 bars, or "on note": waits for your first note), QUANT (how far notes are pulled onto the steps) and MODE
  (overdub adds to the pattern; replace clears the steps the playhead passes as you record over them). Holding
  **REC** to turn them changes nothing else.
- **Step by step**: while stopped, tap **REC**. On Steps, the keys become a keyboard, and a red cursor marks the
  step they write, starting after the pattern's last note. Play a key, or several keys together, to write the
  step; the cursor moves on when you let go. **OCT+** skips a step and **OCT−** goes back one, leaving them as they
  are. To clear steps, hold **REC** and press **OCT+** to clear the step and move on (a rest), or **OCT−** to go back
  and clear the step before, like backspace. On a drum track, the sound is added to the step. Notes from a MIDI
  keyboard (USB, Bluetooth or the jack) write steps the same way when they are for the track on the screen, on its own
  channel or on 12 to 16: held together they make a chord, and the first note's velocity is the step's. Such notes are
  also what a step tap writes next (no SEQ needed: a MIDI keyboard never picks steps), and in chord mode they write the
  held step. A machine scene's track takes none of it until it is baked. Tap **REC** again to stop. Step recording works on the sound pages too,
  with a strip of the bar along the bottom of the screen.
- **Throws** you hold while recording are written into the THROW track's pattern.

<img src="img/screen-step-record.png" width="240" alt="REC tapped on Steps: the red cursor waits on the step after the last note" title="Step record armed">

Hold **HOME** and press **REC** to undo the last change, and hold **HOME** and press **PLAY** to redo it. There is
one level of undo, covering whatever changed last: a pattern with its locks (including CLEAR LOCKS), a track's
sound (or T2 to T8 after RANDOMIZE PRESETS), the master, or the song and scenes.
Known limit: undoing a player change that left Random brings back the track's knobs, but not Random's pitch pools. Its phrase starts again from the track's seeds.

## Sounds

Press **EDIT**. The Engine page shows the track's engine and a picture of it that moves as you turn the knobs (and
with their motion and locks as the track plays). Below are the four knobs, with values from 00 to 99. Turn
**PRESETS** to step to the engine's next sound: first its factory presets, then any user presets you saved from it.
The message tells you what the sound is for and where you are in the list, for example "PAD 3/11". The roles are
bass, lead, keys, pluck, bell, stab, brass, strings, pad, voice, chord, fx, drum and loop; a user preset shows
"PRESET". Each engine's presets start from its plain sound and run through basses, leads, keys, plucks and bells to
pads. Most are dry. Pads, strings, voices and bells send to the reverb, and some plucks and leads send to the
delay. Press **SEL** for the list:

- PRESET picks a preset by name, and ENGINE changes the engine and loads its first sound.
- SCRAMBLE gives you a random sound.
- SAVE AS PRESET and RESET SOUND.
- COPY SOUND, then PASTE SOUND on another track, puts the same sound there, as a preset would: the track keeps its
  own level, pan, player and MIDI OUT. A synth's sound pastes onto a synth track, a kit onto a kit track. Undo takes
  it back.
- FOLLOWS CONDUCTOR sets whether and how the track follows the conductor: no, diatonic, transpose, harmony or
  ch. deg. [Following the conductor](#following-the-conductor) shows what each one does to the same notes.

### Following the conductor

The conductor holds a key, a scale and a chord. A track that follows it has its notes moved to match, and
FOLLOWS CONDUCTOR (on the track's **SEL** list) decides how. Here the conductor is in C major and plays a D minor
chord (D F A). The track plays C E G. The keyboard in each row shows the notes that sound.

| Mode | What it does | C E G sounds as |
| --- | --- | --- |
| no | The track plays its own notes. | C E G <!-- roll: 0,4,7 --> |
| diatonic | Moves each note by the chord's degree (here 1) in scale steps. The notes stay in the scale. | D F A <!-- roll: 2,5,9 --> |
| transpose | Moves each note by the same number of semitones (here 2), whatever the scale. | D F♯ A <!-- roll: 2,6,9 --> |
| harmony | Snaps each note to the nearest tone of the chord. A tie goes down. | D F F <!-- roll: 2,5,5 --> |
| ch. deg | The note's place in the scale picks the chord tone: the 1st degree gets the 1st tone, the 2nd the 2nd, and so on, cycled. The tone is taken in the octave nearest the note. | D A F <!-- roll: 2,9,5 --> |

A note that is not in the scale shows the difference between the modes. Take C♯ in C major, with the same chord:

| Mode | What it does with C♯ | C♯ sounds as |
| --- | --- | --- |
| diatonic | Snaps to C (a tie goes down), then moves one scale step. | D <!-- roll: 2 --> |
| transpose | Just moves it up two semitones, so the result can be out of the scale. | D♯ <!-- roll: 3 --> |
| harmony | Snaps to the nearest chord tone. | D <!-- roll: 2 --> |
| ch. deg | Snaps to C, the 1st degree, so it gets the chord's 1st tone. | D <!-- roll: 2 --> |

Harmony and ch. deg need a chord. Until the conductor has played one, they act like diatonic. A step whose
tonality is **ignore** follows nothing.

Euclid and stars take the key and scale themselves, so harmony and ch. deg do nothing on a track they play:
FOLLOWS CONDUCTOR doesn't offer them there. A track already set to one keeps it, shown in brackets. The setting has no effect while
the generator plays, and works again when you switch the track back to another player.

<img src="img/screen-engine.png" width="240" alt="The Engine page on T2: the engine, its picture, the preset name, and its four knobs from 00 to 99" title="The Engine page"> <img src="img/screen-play.png" width="240" alt="Poly Config: voice mode, portamento, bend range and volume" title="The Poly Config page">

| Engine | Knobs | Presets |
| --- | --- | --- |
| knit | wave, detune, voices, width | 14 |
| rayon | bright, ratio, edge, tine | 10 |
| jacquard | table, scan, bend, ripple | 11 |
| bellows | stops, pedal, rotor, rate | 9 |
| cane | model, timbre, color, damp | 8 |
| voile | model, timbre, color, breath | 7 |
| acid | wave, accent, slide, tune | 8 |
| kit | the model knobs of the key shown | |
| midi | eight knobs, each sending a CC | |

Knit and rayon have a second set of knobs. Press **EDIT**, then turn **SELECT** to the Sub page.

### Knit

<img src="img/screen-engine-knit.png" width="240" alt="Engine on T3 knit, the ribbon preset: two square waves of the unison drawn; knobs wave 50, detune 20, voices 2, width 63" title="Knit">

Knit is the everyday subtractive voice, for basses, brass, strings, stabs and pads. **wave** sweeps from a saw
through a square to a narrow pulse (put an LFO on it for PWM). **voices** stacks one to seven copies of that wave
in unison. **detune** spreads their pitches, finely at first and widely toward the end, and **width** spreads them
across the stereo field. With a single voice, **detune** becomes a slow drift of the pitch instead.

On the Sub page, **osc 2** adds one more copy of the wave, up to 24 semitones above or below the note, and **level**
sets its level (0 turns it off). **sub** adds a sine an octave down, and **noise** adds noise. **detune** also
tunes osc 2, up to 20 cents above its interval, whatever the number of voices. Set osc 2 to 0 semitones with a
little detune for the classic sound of two oscillators beating. To tune osc 2 finely, hold **HOME** and turn
**KNOB 1** ("osc 2 fine"). This goes 50 cents either way and tunes osc 2 alone, without the drift or spread that
detune brings.

A wide unison costs more than an ordinary voice, so knit plays at most six voices, or five when its unison is set
to seven. A new note beyond that takes over the oldest one.

### Rayon

<img src="img/screen-engine-rayon.png" width="240" alt="Engine on T3 rayon, the glass bell preset: the carrier's circle with the modulator turning on it; knobs bright 47, ratio 3.5:1, edge 00, tine 23" title="Rayon">

Rayon is two-operator FM in the DX style, for e-pianos, bells, mallets and basses. **bright** sets how much the
modulator moves the carrier (a soft note gets less). **ratio** sets the modulator's pitch relative to the note. The
left half of the knob gives a detuned 1:1 for slow beating. The right half gives ratios from 0.5:1 to 8:1,
including the inharmonic ones that make bells. **edge** feeds the modulator back into itself, turning it from a
sine toward a saw. **tine** adds a high partial that is struck with the note and dies away within a quarter of a
second; how loud it is depends on how hard you play. This is an e-piano's bark.

On the Sub page, **fall** sets how fast the brightness falls from the start of the note (0 holds it), **floor**
sets how much brightness is left, and **keyscale** makes high notes less bright.

### Jacquard and bellows

<img src="img/screen-engine-jacquard.png" width="240" alt="Engine on T3 jacquard, the spiral pad preset: the wave drawn; knobs table spiral, scan 39, bend 08, ripple 16" title="Jacquard"> <img src="img/screen-engine-bellows.png" width="240" alt="Engine on T3 bellows, the gospel preset: six drawbars, the 8-foot one lit, and the rotor; knobs stops 4, pedal 3, rotor 6, rate 7" title="Bellows">

**Jacquard** plays wavetables. **table** picks one of nine: shapes, nasal, grit, vocal, spiral, fold, octaves,
glass and chirp. **scan** moves through the table's frames, **bend** bends the shape of the wave, and **ripple**
wobbles it with a second oscillator, slowly at first and up to the rate of the note itself.

Every build carries jacquard and voile. BeatNick and Deep Hauser had neither in their earlier versions (BeatNick RC1 and
Deep Hauser RC1 among them). Your projects and user presets from those versions load here unchanged: the same notes, at
the same level. Small changes to the sound made since (the tail of a 909 drum, for one) mean a song is not identical to
the last detail. The song machine picks the same sounds as before. Going the other way, one of those earlier versions loads a
jacquard or voile sound as knit, at knit's own knob settings, the rest of the sound (envelopes, filter, effects, mix) kept.

**Bellows** is the organ, with six drawbars. Its four knobs go from 1 to 8. **stops** picks the registration:
transistor, combo, jazz, gospel, rock, theatre, pipe or church. **pedal** adds the low 16' bar (1 is none).
**rotor** sets how deeply the rotating speaker swirls (1 is none), and **rate** sets how fast it turns.

### Cane and voile

These two engines come from Mutable Instruments' Braids, Émilie Gillet's macro oscillator. Each one is a family of
Braids models. **model** picks one. **timbre** and **color** are Braids' own two knobs, and what they do depends on
the model. The fourth knob is LOOM-8's own.

**Cane** is the physical models: instruments built from their parts, such as a string, a tube or a bell.

<img src="img/screen-engine-cane.png" width="240" alt="Engine on T3 cane, the koto preset: the string drawn between its two ends; knobs model pluck, timbre 55, color 23, damp 43" title="Cane">

| Model | timbre | color |
| --- | --- | --- |
| pluck | how long the string rings | how wide the pluck: hollow to full |
| bow | how hard the bow presses | where it crosses the string |
| reed | how steady the breath (less noise) | the tone of the body |
| flute | how breathy; high is clean | how hard it is blown |
| bell | how long it rings; at the top it never stops | how far apart the partials are pulled |
| drum | how long it rings | from tone to rattle |

**damp** darkens the sound: a softer pluck, a duller bridge or bore, and on the bell and the drum the upper
partials die first. The pluck and the strikes play once on each note. The bow and the breath start again on each
note, and in legato they carry on while the pitch moves. Cane plays at most four voices at once, because each voice
keeps its own strings and tubes in memory. A new note beyond that takes over the oldest one. Very low notes that
the bow or the flute cannot reach sound an octave up.

**Voile** is the voices.

<img src="img/screen-engine-voile.png" width="240" alt="Engine on T3 voile, the ooh choir preset: the voice's formants drawn as peaks; knobs model choir, timbre 78, color 23, breath 23" title="Voile">

| Model | timbre | color |
| --- | --- | --- |
| vosim | the first formant | the second formant |
| vowel | the vowel, through nine | shifts the formants |
| choir | the vowel: a, e, i, o, u | the singer: bass to soprano |
| whisper | how sharp the two peaks are | how far the second peak is from the note |

**breath** is the noise in the voice. On vosim and choir it is the air passing through. On vowel it is the
consonant at the start of each note, from none to long. On whisper it is the balance of noise against a buzz; all
the way up, you get a pure whisper.

Most of these models cost about as much as any other voice, or less. Cane's bell, with its eleven partials, costs
about a third more.

### Acid

**Acid** is a bass line machine after the TB-303: X0X's 303, which is Open303 with the Devilfish's extra controls.
It is the whole instrument, with its own filter, envelopes, accent and slide, so on an acid track the pages hold the
303's knobs. Each Devilfish knob starts at the stock 303's value:

| Page | Knobs |
| --- | --- |
| Engine | **wave** (saw or square), **accent** (how hard an accented note hits), **slide** (how long a slide takes, 2 to 360 ms), **tune** (the 303's tuning, about a semitone and a half either way) |
| Envelope | **attack** (how the filter opens on a plain note: from a snap to a swell, 0.3 ms to 3 s), **decay** (how long the filter takes to close, 0.2 to 2 s), **acc dec** (the same for an accented note, 30 ms to 3 s), **length** (how long a held note takes to fade, 30 ms to 3 s) |
| Filter | **cutoff** (60 Hz to 2.4 kHz, before the envelope opens it: the top half is the stock 303's, from 870 Hz; the bottom half goes darker than a 303 can, which stops at 314 Hz), **reso**, **env mod** (how far each note opens the filter), **low cut** (how much bass stays in the resonance, 350 down to 100 Hz) |
| Sub | **drive** and its **type**: off, soft or rat (a distortion pedal's clipping); **shaper**: how square the square wave is (with wave on square only; most of its change is in the bottom third of the knob) |

The picture on the Envelope page draws the filter's opening and closing over three seconds, an accented note's
dimmer, and the held note's level as a line. An acid track has no filter envelope page, its filter type is the 303's
own, and it plays one note at a time, whatever the Poly Config page's mode.

Accents, slides and ties come from the steps:

- **Accent**: a step with a velocity of 112 or more. Hold the step and turn **KNOB 1**. The "accent" groove adds
  velocity on the beats, which accents them.
- **Slide**: a note that is still held when the next one starts slides into it, without a new attack. Make a step
  long enough to reach the next note (hold it and turn **KNOB 2**), or give the next step the **glide** trick, which
  slides into it even after a short note. Played live, keys held legato slide.
- **Tie**: a long step is one long note. A slide onto the same pitch also keeps the note going, so a held step
  followed by a step on the same note with **glide** sounds as one.

Two acid tracks can play at once. A third takes over the oldest one.

### Kit

A drum track has eleven keys, played on the black keys. Each key has a drum model: kick, snare, hat, clap, shaker,
tambourine, string (a plucked string), conga, tom, fm or sample; one of the x models (x kick, x snare, x hat,
x clap, x tom, x rim, x fm, x noise); sophie; clang; or one of the 909 models (909 kick, 909 snare, 909 tom,
909 rim, 909 clap, 909 hat, 909 open, 909 ride, 909 crash); and, in a build that carries the Fiber Art sound pack
(Deep Hauser), sewing, scissors, punch and knit; in one that carries PhotoSynthesis (BeatNick), shutter, flash, advance
and rewind. The kit is tuned to C: kick G1, snare G3, low tom C3, high
tom G3, conga C4, string C3, fm C5. To pick the key the knobs edit, press a black key or turn **PRESETS**. The four
knobs on the Engine page belong to that key's model:

<img src="img/screen-drum-engine.png" width="240" alt="Engine on T1 kit: the eleven keys as pads, the snare picked; its knobs pitch, length, wires, punch" title="A drum key&#x27;s knobs"> <img src="img/screen-drum-key.png" width="240" alt="The Key page: the snare&#x27;s model, random, pan and volume" title="The Key page"> <img src="img/screen-drum-envelope.png" width="240" alt="ENV&#x27;s Kit env page on a drum track: lag, attack, random and length for the whole kit" title="The kit&#x27;s envelope">

| Model | Knobs |
| --- | --- |
| kick | pitch, length, punch, tone |
| snare | pitch, length, wires, punch |
| hat | pitch, length, metal, focus |
| clap | tone, length, spread, tail |
| shaker | color, length, swell, return |
| tambourine | tone, length, jingle, hiss |
| string | pitch, length, bright, pluck |
| conga | pitch, length, slide, drive |
| tom | pitch, length, sweep, rate |
| fm | pitch, length, mod, feedback |
| sample | sample, pitch (24 semitones each way), start, reverse |
| x kick | pitch, length, tone, sweep · click, harm, drive |
| x snare | pitch, length, tone, snap · wire, body, drive |
| x hat | pitch, length, tone, res · noise, metal, drive |
| x clap | tone, length, drive |
| x tom | pitch, length, tone, sweep · noise, fm, drive |
| x rim | pitch, length, tone, sweep · noise, drive |
| x fm | pitch, length, ratio, mod decay · click, index, drive |
| x noise | tone, length, drive |
| sophie | pitch, length, color, metal · model, feedback, sweep, crush |
| clang | pitch, length, color, metal · model, sweep, feedback, fold |
| 909 kick | pitch, decay, attack, sweep · depth, drive, shape |
| 909 snare | pitch, decay, snappy, tone · drive, shape |
| 909 tom | pitch, decay, attack, size · drive, shape |
| 909 rim | pitch, drive, shape |
| 909 clap | tone, tail, drive, shape |
| 909 hat, 909 open | pitch, decay, drive, shape |
| 909 ride, 909 crash | pitch, decay, drive, shape |
| sewing | rate, sync, hum, click · weight, wobble, pitch |
| scissors | speed, blade, fabric, pitch |
| punch | thud, crack, ring, pitch |
| knit | rate, material, pair, pitch |
| shutter | speed, mech, mirror, pitch · drive, sync |
| flash | whine, recharge, pop, fizz · pitch, sync |
| advance | length, rate, spring, pitch · motor, sync |
| rewind | rate, sync, friction, release · motor, wobble, pitch |

The knobs after the dot are on a second Engine page (turn **SELECT**).

- The **x models** are the eight drum engines of Omodaka9375's MACHINEDRUM, a drum machine in the browser. Their
  pitch is a note number (60 is middle C). Long lengths and high pitches turn the hat into cymbals, and mod decay
  on x fm sets how soon its brightness falls.
- **sophie** is Matt Estela's Sophie, metallic FM percussion. Its model knob picks the voice (fuse, stack, split,
  shard, pipe, boom, or its kick). color sets the inharmonic partials, metal how much FM, and feedback how much
  the operator feeds itself. sweep drops the pitch (turned right) or raises it (turned left), and crush lowers the
  bit depth.
- **clang** is digisophie, the version of Sophie made for the Digitakt: two operators, coarser and cheaper, with a
  wavefolder (fold).
- The **909 models** are athousanddetails' 9W9, circuit models of the TR-909's kick, snare, toms, rim shot and
  clap, with its knobs. On the kick, attack is the beater's click, sweep how long the pitch takes to fall and depth
  how far; the snare's snappy is the wires and tone how long they ring; the tom's size picks the low, mid or high
  tom, and its attack is the stick. shape is 9W9's distortion (diode, clip, sat, fuzz, pdist, fold, crush), which
  drive pushes. Eight 909 hits can sound at once across every drum track; a ninth takes over the oldest.
- The **909 hat, open hat, ride and crash** are 9W9's cymbals: the samples the TR-909 plays its cymbals from (ER-99's,
  as 9W9 has them), with 9W9's knobs. pitch plays the sample slower or faster (two octaves each way), decay sets
  how long it rings. Both hats play the same sample, as on the 909: give the hat and the open hat the same choke
  group so that each cuts the other. The samples live beside the firmware, not in it: the installer writes them
  after an update (about 70 KB, a few seconds). Until it has, these four models are silent, and picking one says
  NO SAMPLES; installing again from the site writes them.
- **Fiber Art** is a sound pack: four models made from short recordings of a sewing room (CC0 recordings from
  Freesound; their sources are in `app/samples/fiber/SOURCES.md`), each recording under a few synthesized layers.
  They come after the 909 crash on the model knob. Deep Hauser carries it; Algol, BeatNick and the Loom-Roman Edition
  don't (there the knob goes past the 909 crash only to a pack the build has, and a project or kit from a build that
  has Fiber Art shows "-" on those keys and plays nothing there).
  - **sewing** is a machine running: a train of stitches over the motor's hum. rate is 1 to 20 stitches a second;
    with sync on it locks to the tempo instead, and the knob picks 1/4, 1/8, 1/16 or 1/32 or their triplets (it shows
    the division). hum is the motor's level, click the needle's level and brightness. On the second page, weight goes
    from a heavy, slow machine (a low motor that spins up slowly) to a light, quick one; wobble makes the rate and
    the motor drift (up to 8 %); pitch moves it all 12 semitones either way. The machine runs while the key or the
    step is held (gated or loop mode); in one-shot mode, on a short step or on a generator's hit it makes one stitch.
  - **scissors** is cutting: while the key or the step is held (gated or loop mode) the scissors snip on, the two
    snips taking turns, until you let go; speed is how fast, 1.5 to 12 snips a second, whatever the pitch. In
    one-shot mode, on a short step or on a generator's hit they make one snip. blade is the blades' ring, dull to
    bright; fabric goes from silk (a quiet, high tear) to denim (a louder, lower one).
  - **punch** is a leather punch: thud is the mallet's thump under it, crack the sharp hit over the press, ring a
    short metal ring after it. The crack and the press play on every hit, a short step or a generator's hit too.
  - **knit** is knitting needles: material goes from wood to metal, pair from one click to a click-clack, and rate
    sets the gap between clicks (250 down to 40 ms). Held (gated or loop mode) they knit on until you let go: the
    click again and again, or click, clack, click, clack; in one-shot mode, on a short step or on a generator's hit
    they play one click or one click-clack.
  Every Fiber Art model has pitch, 12 semitones either way. The punch plays to its end like a one-shot drum (loop
  mode repeats it while held); the last snip or click rings out after you let go, and a pair of needles let go
  between its click and its clack still plays the clack. A knob turned (or a step's lock) while a Fiber Art sound
  plays is heard at once, without a new hit: the machine, the scissors and the needles change their rate and keep
  going (a synced machine stays on the beat's grid); the hum, click, weight and wobble follow; the rings, tears and
  thumps of the others change while they sound, and the needles' pair switch from their next click (a recording's
  pitch changes from its next stitch, snip or click). Their recordings live in the sample bank with the 909 samples
  (about 13 KB): the installer puts them there (and **Repair sounds** on its page puts them back). Until it has, the sounds play only their synthesized layers. The kit
  **Fiber Art** has all four.
- **PhotoSynthesis** is a sound pack of film cameras: four models made from short recordings of cameras (CC0
  recordings from Freesound, and one CC BY recording, credited below; their sources are in
  `app/samples/photo/SOURCES.md`), each recording under a few synthesized layers; the film leader's zip is synthesized.
  They come after the 909 crash on the model knob. BeatNick carries it; Algol, Deep Hauser and the Loom-Roman Edition
  don't (a project or kit from BeatNick shows "-" on those keys there and plays nothing there).
  - **shutter** is one exposure: the shutter opening, then closing. speed is the exposure, 1/1000 s to 1 s in
    photographic stops, then **B** (it shows "1/250", "1s" or "B"). mech goes from a leaf shutter (a light tick and a
    quieter close a moment later) to an SLR's focal-plane shutter (its two curtains and a wider body ring); mirror is
    the slap of an SLR's mirror (0: none, a rangefinder). Held (gated or loop mode) it is a motor drive: on the second
    page, drive sets the frames a second at the fastest speeds, 2 to 10, or with sync on a division of the tempo. Each
    frame adds its own exposure, and the close never runs into the next frame's open: with sync off a slower speed
    always makes a slower burst; with sync on a slower speed never makes a faster one, but the burst moves in whole
    divisions (a frame the exposure would crowd steps to a longer division), so neighbouring speeds often share one
    (synced to 1/32 at 120 BPM, the focal plane bursts on 1/32 from 1/1000 to 1/250, on 1/16 from 1/125 to 1/30, and
    on 1/8 at 1/15 and 1/8). Held on B the shutter stays open until you let go (20 s at most); a tap on B is a
    1/2 s exposure. A held burst or bulb gives way when all 8 drum voices are busy: the next hit takes its voice and
    the burst or the exposure stops there (a held rewind keeps its crank turning). In one-shot mode, on a short step or
    on a generator's hit it makes one exposure. On the Engine page its picture is a camera whose shutter you watch
    work. With mech at 64 or more it is a medium-format camera seen from the front: through its lens, the square film
    gate. At each exposure the two curtains cross the gate (at fast speeds, as a narrow slit). Below 64 it is a
    rangefinder with a leaf shutter: the lens at the centre, its iris opening and closing. Turning mirror above 0
    changes the camera: the focal-plane camera gains its finder hood and a mirror that covers the gate at rest and lifts
    away at each exposure, and the leaf camera an SLR's prism in place of the rangefinder's windows; either shows the
    mirror's slap. At mirror 0 neither shows a slap, as neither makes its sound.
  - **flash** is a flash going off. whine above 0 is an electronic flash: a dry pop, a moment's quiet, then the
    recharge whine rising toward its ready pitch (the knob sets that pitch and the whine's level); recharge is how long
    it takes, 0.3 to 3 s, or with sync on (second page) 1/8, 1/4, 1/2 note or a bar. whine at 0 is a flashbulb: a
    softer, lower pop with a fizz (fizz: its level and length) and a glass tink, and no whine. pop is the pop's size
    and brightness. In one-shot mode the whine plays its whole recharge; in gated mode it stops when you let go. Played
    softly the whine all but goes (it follows the velocity squared), so ghost notes trail none.
  - **advance** is winding the film on: a lever's throw, the pawl clicking over the ratchet, then the cock's clack
    and a spring's tink. length is 6 to 24 clicks, rate 15 to 80 clicks a second, the hand's throw a little uneven;
    with sync on (second page) the whole throw spans 1/8T, 1/8, 1/4T or 1/4 and its clack lands on the beat. spring
    sets the clack and the tink. On the second page, motor makes it a motor winder: an even ratchet over a gear whirr.
    Every hit plays the whole throw, a short step or a generator's hit too; loop mode throws again while held.
  - **rewind** is rewinding the roll by its crank: a rasp and a tick each half-turn while the key or the step is held
    (gated or loop mode). rate is 0.7 to 6 turns a second; with sync on it locks to the tempo, the sewing machine's
    divisions. friction is the rasp's level and length, release the film leader's zip when you let go (0: none, the
    crank just stops). On the second page, motor adds a motor rewind's whirr that speeds up as the roll empties, and
    wobble makes the rate and the whirr drift (up to 8 %). A tap, a short step or a generator's hit is one half-turn,
    without the zip.
  Every PhotoSynthesis model has pitch, 12 semitones either way (the shutter's and the advance's on the first page,
  the flash's and the rewind's on the second). Velocity colours them: harder is brighter, with a heavier mirror slap
  and clack. As with Fiber Art, a knob turned while a burst, a whine or a crank runs is heard at once, without a new
  hit. Their recordings live in the sample bank (about 8 KB): BeatNick's bank, `photo-factory-bank.bin`, puts them
  there (`tools/loom_samples.py factory photo-factory-bank.bin`). Until it has, the sounds play only their
  synthesized layers. The kit **PhotoSynth** has all four.

In every build the installer also writes the screen's larger fonts (the headings, the knob values, the big titles) to
the same place, after every update (Algol and the Loom-Roman Edition too, now that large type is out of them): the
firmware and its resources go together. Until it has, the screen draws everything in its small font and the hints line
says **resources missing: reinstall**; every page and menu still works.

The x models and clang cost up to twice as much as a voice of a built-in model, and sophie and the 909 models up to
three times as much. Even with a kit made of them, the busiest demo stays well within what the FM-1 can do.

On every sound page of a drum track, a black key picks the key the knobs edit. On **EDIT**'s pages the white keys
then put that key on the bar's steps, as on Steps (a tap; again takes it off; they light where it plays), so you can
shape a sound and write it without leaving the page. Hold a white key and turn a knob to lock it on that step (the
key goes on the step if it was not there); hold **SEL** and turn it to clear the lock. Hold **EDIT**, or record, and the white keys play the kit as before.
Turn **SELECT** for the Key page:
the model, random (a variation on every hit), pan, and volume in dB. Its **SEL** list sets the play mode: one-shot,
gated, loop, or choke group 1 to 3. When you change a key's model, the new model starts from its own knob settings.
A sound pack's sound that runs while held (the sewing machine, the scissors, the knitting needles) stops when you let
go (gated or loop mode); the punch plays to its end like a one-shot drum (loop repeats it while held). A short step or
a generator's hit plays one stitch, one snip, one punch (crack and press), or one click or click-clack.
COPY DRUM copies the drum on the key shown, and PASTE DRUM puts it on another key (of this kit or another): its model, knobs,
envelope, filter and sends. Two snares tuned apart start this way. On **ENV**, the list has the key's filter type
(KEY FILTER) and the kit's bus filter (KIT FILTER, on or off) on all four pages.

**Kits.** On a kit track, **EDIT**'s **SEL** list has **KIT** and **SAVE KIT**. KIT loads a whole kit onto
the track: its eleven keys with all their settings, plus the kit's envelope, filter, LFO and character. The track's
level, pan, player and MIDI OUT stay as they are. LOOM-8 comes with eleven kits, named for fibers and cloth. A
build with the song machine has its styles' kits after them (see The song machine's styles), and a build with a
sound pack has the pack's kit last: Fiber Art in Deep Hauser, PhotoSynth in BeatNick.

- **Loom**: the kit a new project starts with.
- **Nylon**: the x models throughout.
- **Elastane**: sophie throughout, rubbery: a bouncing kick, crushed ticks, a latex snap, toms that boing.
- **Wire**: clang throughout, hard and metallic: short, bright and folded.
- **Burlap**: rough and quick: a tight kick, a cracking snare, a ghost snare on the clap's key, a ride.
- **Sequin**: shiny: a long boom, a full-bodied snare and clap, FM toms, a driven shaker.
- **Frayed**: crushed and folded: Sophie's crusher, digisophie's fold.
- **Denim**: the factory 909 samples, with sophie's toms and the x models' conga and shaker.
- **Linen**: short and dry: a tight kick, ticking hats, clicks and a small clap.
- **Velvet**: deep: a round, long kick, the 909 clap, dusty hats and a round conga.
- **Twill**: the 909's own circuits and cymbals (9W9's kick, snare, toms, clap, rim shot and hats).
- **Fiber Art** (Deep Hauser only): the Fiber Art pack, two of each sound on keys 1 to 8:
  a heavy, slow sewing machine and a light, quick one, slow, deliberate cutting through silk and fast cutting through
  denim, a heavy punch and a sharp one, wooden needles click-clacking and a metal needle clicking (the machines, the
  scissors and the needles in gated mode: they run while held).
  Keys 9 to 11 are a kick at volume 0, silent, left free for a sound of your own.
- **PhotoSynth** (BeatNick only): the PhotoSynthesis pack, two of each sound on keys 1 to 8: an SLR at 1/60 and a
  rangefinder at 1/250 (each, held, a motor drive of about 5 frames a second: 4.6 and 4.9, each frame adding its
  exposure; turned to B, held open until you let go), a
  speedlight's pop and recharge whine and a flashbulb, a thumb lever's throw and a motor winder, a hand crank and a
  motor rewind synced to 1/16 (both shutters and both rewinds in gated mode: they run while held). Keys 9 to 11 are a kick at volume 0, silent, left free for a sound of your own.

The other new kits keep the default kit's layout: kick, snare, closed hat, open hat (these two share choke group 1),
clap, low and high tom, conga, shaker, string, and fm (a short FM blip). That way a pattern plays the same parts on
every kit.

SAVE KIT stores the track's kit in one of eight user kits, K1 to K8, named after the track's sound. LOOM-8 asks
before it replaces one. After that, KIT loads your kits just like the others, in any project. User kits are kept
with the user presets, and a backup includes them too.

**ENV** on a drum track has four pages. The first two belong to the key shown, and follow its model:

- **Envelope**: attack (a rise from silence, up to a second), hold (full level, up to a second), decay (a fall to
  silence; at "off", the model's own length decides) and lag (the key starts up to 60 ms late, for a lazy snare
  or a flam). The picture draws the shape, and the line above the knobs shows the key's name.
- **Filter**: cutoff (50 Hz to 20 kHz), resonance, env (how far the key's envelope moves the cutoff, up or down;
  with a decay set, you get a sweep on every hit) and drive (squares off the key while keeping its level).
  **PRESETS** picks the type: off, low-pass, high-pass or band-pass. The picture draws the curve, and shows
  faintly where the envelope takes it.

A key left at its defaults (attack, hold and lag at 0, decay off, no filter, no drive) sounds like its model alone
and costs nothing extra. The next two pages are for the whole kit:

- **Kit env**: lag (a delay before every hit), attack, random (every key's knobs vary on each hit) and length
  (scales the length of every model).
- **Kit filter**: the kit's bus, after the keys are mixed together: low cut, compression, drive and hi cut.
  **PRESETS** turns it on or off.

Each key has its own sends. Press **FX**, then turn **SELECT** to Sends to see the shown key's sends to FX I and
FX II (a black key or **PRESETS** picks the key). This lets you send the clap into the reverb and keep the kick and
the hats dry. A kit has no sends of its own besides those of its keys. A new kit's keys come with a little reverb
on the clap and the fm key, and the rest are dry.

You can lock a key's own settings too. Hold a step and press **ENV**: the knobs now edit the envelope of the
step's key (turn **SELECT** for its filter). That is the key shown if the step plays it, otherwise the first key
the step plays. The line above the knobs names it.

<img src="img/screen-drum-key-envelope.png" width="240" alt="ENV on T1 kit: the snare&#x27;s own envelope, attack 3 ms, hold 4 ms, decay 550 ms, lag 0, its shape drawn" title="A key&#x27;s envelope"> <img src="img/screen-drum-key-filter.png" width="240" alt="ENV&#x27;s Filter page on T1 kit: the snare through a low-pass at 1.2 kHz, resonance 71 %, the envelope opening it, drive 24 %" title="A key&#x27;s filter">

The **sample** model plays a sample from the bank (described below) on the key. sample picks the sample, pitch
tunes it up to 24 semitones either way from its own rate, start makes it begin later, and reverse plays it from
the end back to the start. It plays to the end of the sample, or for as long as the key's decay allows. Four
sample keys can sound at once; a fifth takes over from the oldest.

### Samples

LOOM-8 carries a bank of samples: its own sounds, in the FM-1's flash. On the sample knob come the four drums, a 909
kick, snare, hat and clap, and (once a sound pack is finished) that pack's short sounds after them. The sample model
on a drum key plays them, and the knob shows each one's name.

LOOM-8 doesn't play samples of your own any more (removed in 2026-11, to give the bank's room to the sound packs).
A project, kit or step lock that picked one of yours (user 1 to user 32) still loads: the knob shows "-" there and the
key plays nothing until you turn it to another sample. Samples an earlier version put on the FM-1 stay in its flash,
unplayed, until LOOM-8's sounds are installed again; the installer then writes the bank with LOOM-8's own sounds
alone. If you want those samples' bytes, back them up first (the backup page, or `tools/loom_samples.py backup`).
(Twelve places after the clap held a noise sweep, piano, upright bass, strings, brass, flute, an orchestra hit and a
vinyl loop until an earlier build, then the breaks for the slice engine; they play nothing now, and the sample knob
passes over them.)

LOOM-8's own sounds live in the sample bank, not in the firmware (since 0.8). The bank holds 134 KB (about 12 seconds
at 22 kHz; before this build, 214 KB: the flash it gave up holds the FM-1's own factory settings, its Bluetooth data
and its voices, which LOOM-8 never writes). The four drums and the sound packs' sounds take about 30 KB of it. The
installer puts them there, and puts them back whenever they are missing: press **Repair sounds** on its page
(<https://romanjeff.github.io/fm1-loom-algol/>, in Chrome or Edge with the FM-1 connected by USB). It picks the sounds that
belong to the build on the FM-1. LOOM-8's own samples page has another set: don't use it here. Without the sounds the
kits and presets that use them are silent and the picture says "install the sounds: samples page"; that means **Repair
sounds**.

The four breaks (classic, heat, choke and ecstasy) left the firmware in 0.7, and since 0.12 there is no way to
install them: they and LOOM-8's sounds no longer fit in the bank together, and the slice engine that played them is
gone. The sample knob skips their places. A project saved with one of them selected shows "not in this
build: turn K1" on the picture, and plays nothing there until you turn to another sample.

### The sample and slice engines (removed)

The sample engine, which played a sample at the pitch of the note, and the slice engine, which cut a loop into even
slices, were removed in 2026-11 to make room in the flash for new players; their presets went with them. A project or
user preset saved with either loads that track as knit, its engine knobs at knit's defaults and the rest of the sound
(envelopes, filter, character, LFO, sends) as it was. The kit's sample model still plays LOOM-8's own samples.

**From the command line.** In the firmware's folder:

```sh
pip install mido python-rtmidi
python3 tools/loom_samples.py info
python3 tools/loom_samples.py factory
python3 tools/loom_samples.py backup bank.bin
python3 tools/loom_samples.py restore bank.bin
```

`info` lists LOOM-8's sounds on the FM-1. `factory` installs them (it does nothing when they are there already).
`backup` keeps the bank as it is in a file, and `restore` puts a backup's LOOM-8 sounds back (samples of your own in
it are left out). The sound stops while the FM-1 writes the bank. When the screen says LOADED, the FM-1 has checked
every byte.

### MIDI

The **midi** engine plays an outside synth instead of a sound of LOOM-8's own. The track makes no sound on the FM-1.
Its notes (keys, steps, the arp, strums) go out over USB on the track's own channel, T1 on channel 1
up to T8 on channel 8, whether or not the track's MIDI OUT is on.

It has eight knobs: four on the Engine page and four more on Engine 2 (press **EDIT**, then turn **SELECT**). Each
sends a CC on the track's channel whenever it moves, whether you turn it, a step's lock moves it, or recorded
motion plays it back. The picture shows all eight as bars, the page's four bright, each with its CC number under it.
To change which CC a knob sends, press **SEL** and turn KNOB 1 CC to KNOB 8 CC (0 to 119). They start as 74, 71, 73
and 72 (cutoff, resonance, attack and release on most synths), then 1, 75, 91 and 93 (mod wheel, decay, reverb and
chorus).

A MIDI track has no envelope, filter, LFO, character or sends, so **ENV** and **LFO** take you to its knobs, and
**FX** shows only FX I, FX II and Throws. Poly Config keeps its glide, voice mode and octave. SCRAMBLE sets the eight
knobs at random and leaves their CC numbers alone. The track's CC 9 still mutes it, but the other CCs coming in on
its channel do nothing, so a synth that echoes CCs back can't change the CC numbers.

### The synth pages

On the Engine page, turn **SELECT**. On knit, rayon and acid the next page is Sub. Then comes Octave Range, which sets
the sound's octave, from two down to two up (bass presets come an octave or two down). This moves the notes the track
plays, the steps included. The last page is Poly Config: poly, mono or legato, portamento, the bend range (off, 1 to
7 semitones, or an octave) and the track's volume.

<img src="img/screen-envelope.png" width="240" alt="ENV: the amp envelope&#x27;s attack, decay, sustain and release, drawn" title="The Envelope page"> <img src="img/screen-filter.png" width="240" alt="ENV&#x27;s Filter page: an lp24 filter at 481 Hz, its curve drawn; PRESETS turns the type" title="The Filter page"> <img src="img/screen-lfo.png" width="240" alt="LFO: a wave LFO at 1/4 moving the filter cutoff, its shape drawn" title="The LFO page">

**ENV** has the amp envelope first. Next comes the filter: cutoff in Hz, resonance, envelope amount and key
tracking, with **PRESETS** turning the type (lp24, ladder, lp12, hp12, bp12, off). Last is the filter's envelope.
**FX** has the track's character (below), then its sends to FX I and FX II, its pan and its level, then the two
effects. **LFO** has the type and its first three knobs on page 1, and its fourth and fifth on page 2. When you
pick a new type, it starts from its own defaults:

| Type | Page 1 | Page 2 |
| --- | --- | --- |
| wave | speed, amount, destination | parameter, shape |
| drift | speed, amount, destination | parameter, envelope |
| wobble | speed, vibrato, volume | envelope, shape |
| pump | source, amount, hold | release |

Turned left, the speed knob is synced, from 2/1 to 1/64; turned right, it runs free in Hz. The destination is a
module, and the parameter is one of that module's four:

- synth: the engine's four knobs
- envelope: attack, decay, sustain, release
- filter: cutoff, resonance, envelope, key tracking
- voice: volume, pitch, pan, character

A destination marked "free" keeps running instead of restarting on each note.

### Character

Every voice of a synth track has its own effect after the filter and before the sends: its character. Each voice
is shaped separately, so a chord driven hard stays a chord. Press **FX** to open the Character page. It shows the
type, what it does, and a picture of it: either the curve a sample goes through, or what it does to a wave. The
faint line is the sound without it. **PRESETS** turns the type. The knobs are type, amount, tone and mix (dry to
wet); at mix 0 the character is off. Each factory preset has its own character, so a preset is a whole sound.

<img src="img/screen-character.png" width="240" alt="FX&#x27;s Character page on T2: drive, a soft saturation, its curve drawn; knobs type, amount, tone and mix" title="The Character page">

| Type | Amount | Tone |
| --- | --- | --- |
| off | | |
| drive | How hard it saturates (the level stays the same). | A low-pass after it, 400 Hz to 20 kHz. |
| fold | How far the wave folds over (the level stays the same). | The bias: away from the middle, it folds one side more. |
| crush | How far it drops. | What drops: left the sample rate, right the bits, the middle both. |
| tilt | The pivot, 150 Hz to 6 kHz. | The tilt: left darker, right brighter, 6 dB each side at the ends. |
| tape | Worn tape: saturation, plus a pitch wow that deepens with it. | The top-end roll-off, 1.5 to 18 kHz. |
| sampler | An old sampler's grain: a lower rate and fewer bits. | Its output filter, 2 to 20 kHz. |

You can lock the amount, tone or mix on a step like any knob: hold the step and press **FX**. The LFO can reach
the amount through the voice module's fourth knob, "character". On a kit, the character belongs to the whole kit
and comes after its bus filter (the keys' sends are taken before it). A kit's tape has no wow.

The ring modulator type left the firmware in 0.12, to make room for new features. A project, sound or kit saved with it
loads with its character off (its amount, tone and mix kept), and saves that way.

## Players

Press **ARP**. **KNOB 1** picks the player: off, arp, strum, hold, random, euclid, stars or nebula. A kit has off,
euclid and stars, and groove where the build offers the song machine.

<img src="img/screen-players.png" width="240" alt="Players: the arp at 1/16, up, one octave, with C4 E4 G4 held" title="The arp">

- **arp** plays the held notes one after another. Page 1 has the speed (1/4 to 1/64, with triplets and the dotted
  1/8D and 1/16D), the pattern
  (up, down, up down 1, up down 2, as played, random) and the range. Page 2 has the note length, a style, glide
  and stereo. Page 3 is hold.
- **strum** plays a chord from one key, built on that key in the conductor's key and scale. At first it plays a
  triad, so the white keys in C major give C, Dm, Em, F, G, Am and Bdim (the harmonic field). Hold up to eight
  keys together and they become the chord (you hear them as you hold them). From then on, one key plays that
  chord moved along the scale: a C7 gives Dm7 on D and G7 on G, and a note outside the scale stays where it is.
  A key outside the scale plays the chord exactly as you held it, moved to that key. Roll strums the chord, up to
  one note per step.
- **hold** keeps the notes you play until you play the next ones.
- **random** generates each step's note from a pool of pitch classes. The steps are its active slots: tap a step to
  switch it on, and with no step set every step plays (the slots show dim). A step's note only sets the register
  (C4 for a plain tap): the pool gives the pitches, and the pattern's length and scale give the grid. Pick the pool
  on Steps: hold a step and press **SEQ** (as for a chord), and the keys toggle the current pattern's notes. With no
  pool picked, every pitch class is used. The pool is per pattern. A dot under a key marks a note your follow mode
  allows: the conductor's scale, or the chord tones for **harmony** and **chord deg**. A track that follows the
  conductor still harmonises its generated notes, and a step's own options apply to them as to a written note's
  (ignore the progression, transpose only, a move by the scale). The player's parameters are spread over three
  pages:
  - **note %** is the chance a step sounds.
  - **pitch %** is the chance the pitches re-roll when a generator cycle ends. At 0 % the phrase repeats exactly, at
    100 % it changes every cycle.
  - **rhythm %** is the same for the rhythm: which steps sound, and their timing, velocity and length.
  - **time %** is the chance a step comes late, by a random amount up to half a step. At 0 % every step is on the
    grid, at 100 % every step is late, by anything from nothing to half a step.
  - **length** is the generator cycle, in steps (1 to 64). It counts the track's steps, so it need not match the
    pattern. With pitch % and rhythm % at 0 %, 16 steps and a length of 32 make a phrase that takes two passes
    through the pattern before it repeats, and 32 steps and a length of 16 play the same phrase twice in one pass.
  - **vel %** is the chance a step's velocity changes, to anything from half to one and a half times its own.
  - **gate %** is the chance a step's note length changes, to anything from a tenth to twice its own.
  - **oct down** and **oct up** (Players 3) are how far a note may stray from the step's own octave: how many
    octaves below it and above it, 0 to 3 each. At 0 and 0 every note stays in the step's octave; 1 and 1 spreads
    over three octaves around it. A step's own octave is its note's, shown under its **on** (hold **SEQ** and press
    **OCT-** or **OCT+** to move a pattern's notes), and C4 for a step with no note set.
- **euclid** makes rhythms: up to four Euclidean generators (pulses in steps, rotated, each with a note and a
  velocity) combined by or, and, xor, nor, nand or sub (the first generator without the cells of the others).
  Euclid plays live, as a layer over the track's steps: with LAYER (page 3) on overlay the steps play and the pulses
  play on top (a step note and a pulse of the same pitch sound once, at the louder velocity); on replace only Euclid
  plays.
  Each generator loops on its own length and all restart at the pattern's loop end. **SEL** has BAKE TO STEPS (what
  you hear over one loop written into the pattern playing, then Euclid off; one undo puts the steps back and Euclid
  on), BAKE TO NEW PATTERN (the same into the first empty pattern, which the track then plays: while playing from the
  next bar, Euclid going off then; the original is kept)
  and RESET GENERATORS. Page 1 is pulse, steps and rotate of the generator picked on page 3 (GEN); page 2 is its
  note (a kit: its sound), velocity, on and the logic. On a kit the note is a sound.
- **stars** plays notes live from a rotating star catalog on the track, at 96 ticks to the beat. Page 1 is the
  catalog, spin and tilt; page 2 density, spread, velocity and entropy; page 3 gate, polyphony, octave and
  probability. On a kit, spread and octave become MAP (height or star) and SOUNDS (the set of sounds it may hit;
  the black keys switch sounds in or out). The track's steps do not sound while stars play.
- **nebula** plays a slow cloud of particles live on a synth track (not on a kit). Each particle orbits at its own rate around a shared speed
  and plays a note each time its orbit rises through the plane: soft, long notes (4 ticks to 4 beats: the faster the
  particle, the shorter), snapped to the conductor's key and scale. At most four notes start on one tick, fewer when
  the track holds fewer voices. On a MIDI-engine track the notes go out over MIDI and up to four start a tick: nothing
  ends an older note to make room (there are no voices to count), and at most 16 of the track's notes are waiting for
  their ends at once (a note that would be the 17th is dropped and counted). Page 1 is COUNT (1 to 64 particles),
  SPEED (shown in radians a beat; with many particles at a high density it is held below a ceiling, and the page shows
  the speed that plays) and DENSITY (the chance a crossing plays); page 2 is SPREAD (how far the particles' rates
  differ, 0.00 to 0.50), OCTAVES (the range), OCTAVE (the lowest) and DRONE (the drone's level, 1 to 100, or off).
  Under the cloud a **drone** holds a chord: the Drone page is CHORD (Degree, one note, to four-note chords such as
  I-III-V-VII), DEGREE (how far above the key's root the chord's root sits: root, m2 .. M7), INVERT (each step lifts
  the lowest note an octave) and PULSE. The chord sits in the cloud's lowest octave, snapped to the key and scale like
  the particles, at the drone's level as its velocity (no groove). It is struck once when the track starts and then
  held; it is struck again only when what it should play changes (the key, the scale, the chord, degree, inversion,
  octave or level). PULSE (off, 4 beats, 2 beats, 1 beat, 1/2, 1/4) re-attacks the held chord once each period, on the
  beat; off (the default) holds it. The drone takes its voices from the track's: at most one fewer than the track can
  hold (one is always left to the particles), so a four-note chord on a six-voice track leaves two for the particles and
  on a four-voice track (cane) plays three of its notes, the lowest. A mono or legato track (and acid) plays no drone.
  When the synth runs out of voices it takes every other note before a drone note, but under heavy pressure (many
  tracks holding notes at once) a drone note can still be taken: it comes back at the next drone edit, pulse or start.
  The drone stops with the transport, a mute and a change of player, and comes back at the next start, at the unmute and
  when you switch back. Loading a sound preset on the track or picking its engine strikes it again at once. A panic
  silences it until you start again, change the player or edit the drone (its level, chord, degree, inversion or
  octave); a mute, a key change or a PULSE change leave it silent. QUANT (hold **REC**) pulls the particles' notes onto
  the track's steps, as for stars. A known behaviour: with many fast particles and a high QUANT, more notes land on a step
  than the line can hold (six wait at most), so the rest play at their own tick and some are dropped when the block's note
  budget is spent. At 64 particles, top speed, QUANT 100 and 300 BPM, about 4 % of the cloud's notes are dropped
  (counted in the drop tag), against well under 1 % at QUANT 0. There is no bake. **SEL** has RESET GENERATORS: the settings
  go back to their defaults and the cloud starts again from its first position, as it does at every start from the
  top. Turning SPEED while it plays is smooth; turning SPREAD moves every particle at once, so the cloud jumps (and a
  note can come early or be skipped) as you turn it.
  The picture on its pages shows the cloud as stars' does its catalog: the plane is the ellipse, seen from above and in
  front, and each particle is a dot, bright and larger above the plane, dim and smaller below it (a louder particle is
  brighter). Each particle's path is drawn as a very faint line, fainter still the more particles there are, so 64 do not
  become a mesh. A dot flashes where it rises through the plane and plays a note; a crossing that plays nothing (the
  density, or more notes on the tick than the track has voices) does not flash. The ring about the cloud is the drone:
  its size is the drone's level, it is absent while the drone is off, muted or stopped, and with PULSE on it swells at
  each re-attack and shrinks over the period. At the right are the track's last notes, the newest bright. Stopped, the
  cloud rests at its first position.
- **groove** (a kit's, where the build offers the song machine) plays a style's drums live: the genre's standard
  pattern for a family of the style (its kick, backbeat, hats and two percussion lanes on the kit's keys, the family's
  swing on its own lanes), a variation bar where the family has one, and a fill bar every FILL bars. Page 1 (Groove) is
  STYLE (hip hop to techno), FAMILY (auto: the seed picks among the families whose tempo range holds the tempo times
  the speed, as for a machine scene's style; or 1 to 4, that one) and FILL (every 4, 8 or 16 bars); page 2 (Groove 2) is
  SPEED (1/2x: half time, each step two sixteenths; 1x; 2x: double time), ENTROPY, CRASH and SEED (auto, or a number:
  **PRESETS** steps it). ENTROPY adds ornaments that change from bar to bar: ghost notes on the snare and hat, a kick
  pickup late in the bar, a roll's count moved by one, now and then a hat roll, the velocities humanised inside their
  loudness (ghost, hit, accent); the kick and backbeat of the pattern are never moved or dropped. Above 60 it may also
  move, at a phrase's line (8 bars with FILL 8), to one of two other sections of the scene and back: another family in the
  tempo's range, which sticks for a while (the drums and, in a machine scene, the sounds change together). With CRASH on
  (and a style that uses one: new wave, goth, house, trance) a crash (key 10) plays on step 1 of the scene's first bar,
  after a fill and when a section starts; in hip hop, house and techno the bar before a section change drops its kick.
  The bars count from the scene's start,
  so a scene sounds the same every time it plays. The track's GROOVE amount does not apply: the style swings it. Muted,
  it keeps time (the pump still hears it). When notes are short (many tracks generating at a fast tempo) the kick and
  backbeat are the last refused. In a machine scene (tracks 1 to 4) STYLE, FAMILY, SPEED, ENTROPY and SEED are the
  scene's (what plays): the pages show them and the knobs set them there, each turn an undo step (STYLE as **ALGO** on
  HOME page 1, with the style's sounds; FAMILY with it); FILL and CRASH are the track's in every scene. On any of tracks
  1 to 4 the family and the sections are the scene's (from track 1's seed and speed); the ornaments are the track's own.
  BAKE SCENE TRACK records its four bars (below); the baked pattern's GROOVE amount is set to 0 (the swing is in the
  steps' nudges). A known approximation: a step holds one nudge, so where a family swings some lanes and not others (its
  kick and snare straight, its hats swung) a step that has both bakes all its hits at the first one's tick: the swung
  hats of that step come straight.
- **bass** (a synth's, where the build offers the song machine) plays a style's bass line live, and carries the chord
  progression: the conductor follows it. Each phrase (track 1's FILL bars when track 1 holds a Groove record, else 8,
  counted in track 1's bars) it draws a progression of LENGTH bars in the project's key and scale (one of the style's own
  progressions that suit the family, or a walk by the usual chord functions: I, IV, V, vi, ii and their minor
  relatives), and each bar plays the family's bass rhythm on that bar's chord: the root, its octave, fifth, third,
  seventh as the rhythm writes them. With the knobs where they start the rhythm plays exactly as written. Page 1 (Bass):
  **NOTES** (50: as written; lower drops the rhythm's weakest notes first, the sixteenths, then the eighths, then the
  beats, never the first; higher fills its rests, the eighth off-beats first, with the note before or its octave,
  never inside a slide); **ANCHOR** (above 50 the beats turn to the root more and more; at any value the bass's own
  choices lean to the root, and the progression leans to start on and return to I); **LEAP** (the notes the bass
  chooses from, for the rhythm's "player's choice" steps and the passing notes: 1 the root and its octave, 2 adds the
  fifth, 3 the seventh and third, 4 to 7 the scale's notes that many steps away; from 3 on, the last note before a
  chord change may lead into the next root from a step away). Page 2 (Bass 2): **OCTAVES** (off: no jumps; +1, +2: an
  off-beat root may jump up one or two octaves now and then; the rhythm's own octaves always play), **LENGTH** (the
  progression: 1, 2 or 4 bars), **OCTAVE** (the register: E1, the roots sounding from E1 to D#2, about 41 to 78 Hz, in
  every key, whatever octave the sound itself is set to; E2 to E4 an octave up each) and **STYLE**. Page 3 (Bass 3):
  FAMILY, SPEED, ENTROPY and SEED (**PRESETS** steps it), as the Groove's. ENTROPY varies the choices and adds passing
  notes on empty off-beats from loop to loop; the rhythm, the downbeats and the progression stay (at 0 every pass of
  the progression is the same). In a machine scene the sections (above 60) follow track 1's entropy, so drums and bass
  change section together. On an odd sixteenth a note comes late by the family's swing (the track's GROOVE amount does
  not apply); a tied note slides into the next. When the conductor FOLLOWs the Bass's track (a machine scene sets
  FOLLOW to track 2), the Bass sets the chord itself at the first tick of each chord, up to its seventh, so a track
  that follows the conductor in harmony (Chords, an arp, steps) moves with the progression, muted or not; the bass's
  own notes are never moved by the conductor. In a machine scene STYLE, FAMILY, SPEED, ENTROPY and SEED are the
  scene's, as the Groove's; the others are the track's. BAKE SCENE TRACK records its progression (LENGTH bars; twice
  that at 1/2x, up to 64 steps), and a baked Bass still leads the chords: its steps' notes set them, as any FOLLOW
  track's do.
- **chords** (a synth's, where the build offers the song machine) plays chords that follow the conductor: whatever
  chord the conductor holds (the Bass's progression in a machine scene, or any track it FOLLOWs, or its own keys), the
  Chords play it, so their root is always the bass's. They never pick chords of their own. Each bar they play the
  style's stab rhythm (hip hop's off-beat stabs, house's step-3 stab, techno's chord-memory figure; goth has none: its
  chord comes once a bar, as a pad), voiced the style's way: hip hop and trance close to the chord before, so the voices
  move as little as they can; house rootless (a chord of four tones or more leaves its root to the bass); new wave and
  techno in parallel (the chord's shape moved with the root while the chord's kind stays, Detroit's chord memory; a
  chord of another kind takes the same inversion and register from its own notes, so every note stays in key); goth in
  open fifths (root, fifth, octave). Page 1 (Chords): **CHANGE** (0: a new chord only when the conductor's changes; higher, a chance per
  change of a transition chord on the last beat before it, the next chord's V or a chord a step away; this needs a
  live Bass leading the conductor, as only it knows the next chord: without one the knob shows "-"), **HOLD** (0:
  short stabs on the rhythm's steps; up to 50 each stab rings longer, from a sixteenth to a beat, never past the next
  stab, and a style with no stab rhythm rings from half the bar to all of it; above 50 the later stabs are tied over
  and the chord moves to the bar line, and the bar's last chord may tie into the next bar (a tie the next bar does not
  carry on ends at that bar's end), until at 100 one chord is struck per chord and held through it, across bar
  lines), **COMPLEX** (the colour: up to 24 plain triads, then
  7ths, from 60 the chord's whole colour, 9ths and sus chords, from 85 a plain triad gains its 7th; "style" takes the
  style's own: 7ths and 9ths for hip hop and house, Detroit's 7ths for techno, triads for new wave, goth and trance).
  Page 2 (Chords 2): **PLAYFUL** (how often a chord takes another inversion or an open voicing instead of the nearest),
  **OCTAVE** (where the chord sounds: its lowest note near C2 to C6, whatever octave the sound itself is set to;
  PLAYFUL acts on the close and rootless styles only),
  **VEL** (the velocity) and **STYLE**. Page 3 (Variation): **VEL VAR**, **LEN VAR** and **GATE VAR** (each note of
  each chord gets its velocity, its length in steps and the part of its last step it sounds varied by up to that
  much, drawn anew every loop, whatever ENTROPY says) and **ENTROPY** (how often a chord is voiced another way from one
  loop to the next, and a transition chord picked another way; at 0, with no variation and every NOTE at 100, every
  pass sounds the same). Page 4 (Notes): **NOTE 1** to **NOTE 4**,
  each chord note's chance to sound, from the lowest up (0: never; at 50 about half the time). **PRESETS** steps the
  SEED. SPEED (1/2x to 2x: the rhythm at half or double time) is page 2's in a machine scene; elsewhere the Chords play
  at 1x. In a machine scene STYLE, SPEED, ENTROPY and SEED are the scene's, as the Bass's; the phrase and the sections
  are track 1's. When the conductor holds no chord the Chords are silent. Turning a knob while a chord rings leaves
  it ringing: the bar is planned again, a turn of OCTAVE, COMPLEX, PLAYFUL or STYLE voices the chord again at the next
  stab, the others act at the next stab too. Muted (or in a fill) a held chord stops; heard again, it sounds again at
  the next step. When many tracks play at once a chord note may come a tick or two late (the notes a block of sound may
  start are limited), never dropped. BAKE SCENE TRACK records the progression's length (the Bass's, on track 2), its
  held chords as long steps.
- **fugue** (a synth's, where the build offers the fugue machine) plays one voice of a four-voice fugue live, in
  compose as in a fugue scene: the voice is the track's place in its group of four (tracks 1 and 5 the soprano, 2 and
  6 the alto, 3 and 7 the tenor, 4 and 8 the bass), and the lowest-numbered fugue track leads: its seed is the theme's,
  and its THEME and STRICT are the whole fugue's. A second fugue track on a voice already taken plays nothing. Page 1
  (Fugue): **THEME** (auto, 1 bar or 2 bars: the subject's length), **OCTAVE** (-1, 0 or +1: the voice an octave lower
  or higher) and **STRICT** (0 to 100, 80 to start: the Strictness, its bands as on HOME page 1 in fugue mode). Page 2
  (Fugue 2): **BUSY**, the voice's busy level (how many notes the voice plays): low, mid or high; and **ENTROPY**.
  **PRESETS** steps the SEED. A change is heard from the next bar the fugue builds. In a machine scene (tracks 1 to 4)
  STRICT, BUSY, ENTROPY and SEED are the scene's (what plays, as HOME pages 1 and 2 set them): the pages show them and
  the knobs set them there, each run of turns an undo step; THEME and OCTAVE are the track's in every scene. In a fugue
  scene the soprano's SEED is the theme's, so **PRESETS** leaves it as it is there ("the theme's"). Above the knobs, the
  picture shows the bar playing as one roll, all four voices on it, each in its track's colour: the voice stating the
  theme (or its answer) is drawn thick and bright, and tagged THEME or ANSWER under the roll in its colour; the others
  are thinner. The C rows are named at the left, the sixteenth playing is lit, and the notes sounding on it glow. Its
  top line says where the fugue is: the exposition, or in a development cycle an episode, an entry or the cadence; the
  bar in that section ("bar 5 of 16"); and the chord. Stopped, it says "press PLAY: the fugue". (A build may leave the
  picture out to save room: the page then shows the knobs' values only.)
- **the arp lead**: in a machine scene the arp on tracks 1 to 4 (track 4, the lead) follows the chords. While no key is
  held and no step plays, it plays the conductor's chord (a transition chord while the Chords play one), from the next
  beat, its lowest note from an octave above the Chords' register up (their OCTAVE as set on the Chords page of the
  track playing them, or of track 3 when none does: C5 at OCTAVE 4) plus the style's lead register, and always above the
  Chords' highest note, whatever octave the sound itself is set to, from the scene's first bar on (at the top of the
  range it folds an octave down rather than squeeze into one note). Its
  rhythm is the style's lead where the lead is an arp: trance, and the synth-pop (new wave) and coldwave (goth)
  families, on a per-beat cell (1-3-5-8, or trance's 1-5-8-5) of sixteenths or eighths with the style's share of rests.
  Elsewhere it plays a **melody** the scene's seed draws, in the style's kind of lead: a **motif** (hip hop, house: two
  to four notes a bar with rests, a call in one bar and its answer in the next), a **riff** (new wave, goth, Detroit and
  rolling techno: a one-bar figure repeated, changed on the phrase's last bar) or a **303 line** (classic trance,
  minimal techno: sixteenths with accents and octave jumps, sliding on the Acid engine). The melody's notes are the
  scale's, with a tone of the chord on beats 1 and 3 (it moves onto each new chord), and never a semitone against a
  note the chords sound (over a borrowed chord it takes that chord's own tone: the leading tone over V in minor). A motif
  or riff sits from the first scale note at or above the lead's register (C5 with the Chords at OCTAVE 4), a 303 line two
  octaves lower (C3). At entropy 0 it repeats exactly each phrase; more entropy varies a note by a step, adds a pickup or moves a
  note a step late. When the scene's high entropy moves it into another section, the lead draws a new motif there,
  and the same motif each time it comes back. Played from the scene's start it is always the same. It is silent while
  the family playing has no lead (Berlin techno). A key held takes over as it always did (on the same
  grid), and when you let go it goes back to the chord. Page 2's speed (1/2x to 2x) multiplies the style's grid. On
  the arp's Players pages in a machine scene, the knobs the style sets show "style" and do nothing (turned, they say
  so): the speed always, and the pattern and range in the styles with a per-beat cell (new wave, goth, trance). In
  compose mode the arp is as it always was. BAKE SCENE TRACK records it as it plays (the progression's length);
  at 2x two notes may fall in one sixteenth, and the baked step then holds both, as a two-note chord.

On the Euclid and Stars pages **PRESETS** picks the generator (Euclid) or the catalog (Stars). It never changes
the track's sound: set the sound on the Engine page as before, and the generator pages leave it alone. The SEL
list on these pages holds the generator's actions only.

Baked Euclid notes are ordinary steps. A step holds one velocity and one condition: where a pulse joins a step
of other notes it takes the step's velocity, and a pulse joining a step with a condition shares that condition.
A step holds four notes: more pulses on a crowded step are dropped (the message says how many). Steps outside the
pattern's loop are not heard, so a bake leaves them as they are. The pulses never follow the brain: a step made of
pulses alone gets the tonality trick "ignore progression" so that it sits out the brain as they did, but a pulse that
joins a step of your own notes takes that step's tricks (one pair per step) and, on a routed track, follows the brain
with them. Timing and the groove's velocity are the same baked as live; a pulse that joins a step of your notes plays
for that step's length.

**Baking a machine scene's track** (the song machine, where the build offers it). On one of tracks 1 to 4 of a machine
scene whose player runs (Euclid, stars, nebula, the song machine's players and the arp lead), **SEL** has BAKE SCENE TRACK in place
of Euclid's two bakes. It needs the transport running (PLAY FIRST otherwise): it says BAKING, waits for the track's
next loop to begin (the track's length; Groove four bars, Bass, Chords and the arp lead their progression; 16 to 64 steps) and
records that loop as it is heard into the track's first free pattern (no notes, no locks, played by no scene and baked
by no other). At the bar line that ends the loop the scene plays that pattern with its player off, for this scene only:
the same player in another scene keeps playing live. If all eight patterns are in use it says PATTERNS FULL and does
nothing. A scene change, a stop or another player while it waits or records loses the bake (BAKE LOST): nothing is
kept. A panic keeps it. While it waits or records, undo and redo say BAKING and do nothing, and the pattern it records
into cannot be picked (BAKING), so no edit reaches it. One undo puts the scene back to live (the player at once, its
pattern at the bar) in the scene it was baked in, whichever scene you are in; redo bakes it again (the player goes off
when the pattern comes in at the bar). Turning the player knob on a baked track makes it live again with the player
you turn to, and the scene goes back to the pattern it had before the bake: both at the next bar line, together, so the
player never plays over the baked pattern (stopped: at once); the baked pattern is kept, an ordinary pattern you can
pick. One undo bakes it again (the baked pattern and the player off at the bar); redo makes it live again at the bar.
A step holds one onset, one velocity and one length for its notes: notes that land in one step at different ticks bake
at the first one's tick (a step's window is from 11 ticks before it to 12 after), at the loudest velocity and the
longest length, four pitches at most (more are dropped). A kit step holds the sounds hit; a sound hit at another
velocity than the step's first hit keeps its own (a lock: with the project's locks full, BAKED, LOCKS FULL, the hits
kept at the step's velocity), and a sound hit again inside the step becomes that sound's own ratchet (multiply, as its
own trick: the step's other sounds still hit once). With the project's locks or hit settings full, a roll on a sound
alone on its step becomes the step's multiply, and otherwise its extra hits are dropped (the message counts them). The notes are the
player's own, so a baked step ignores the conductor; a note held past the loop ends at its end. On the first pass
after the bake the first step's notes sound on the bar line (a pattern's first step after a switch plays at once).

**A machine scene's sound** (the song machine, where the build offers it). Each machine scene can name, for tracks 1
to 4, a sound: a preset of an engine (a factory one, or a user preset you saved); for track 1, the kit, a kit (a
factory kit, or one you saved with SAVE KIT). A sound of the other kind (a kit named for a synth track, a synth preset
for the kit) is refused and the track keeps its own. A user preset or kit saved again into its slot loads again where a
scene names it. When the scene starts, its sound is
the track's from the scene's bar line: the first note on the line already plays it. A scene cued, or the song's next
slot, gets its sound ready during the bar before, so nothing waits. A track whose sound is already the one the scene
names loads nothing (so a song moving between scenes that share a sound does not disturb it); a sound you have edited
since it loaded is no longer that preset, and the scene loads its own again. The notes sounding at the line are let go and
play out on the sound they had (their own release, their timbre unchanged: no tick, however different the new sound);
a kit's hits choke over 5 ms. The line's notes play the new sound. (The track's LFO and its mix are shared: they follow
the new sound at once.) Loading a preset by hand under a held note still changes that note's sound where it stands, as
before. A scene naming a preset this build does not have keeps
the track's sound.

A MIDI-engine track can host Euclid and Stars like a synth: the generator's notes go out over MIDI on the track's
channel.

The arp and the strum play the track's steps too. A step's notes are arpeggiated for as long as the step lasts
(give it a longer **LENGTH** for more notes), together with any keys you hold. A step with a chord is strummed in
the strum's direction and roll, and every note ends with the step. A step with one note strums the strum's chord
from that note, just as a key does. When you change the player, or turn its hold off with no key down, it lets go
of whatever it was holding; moving between off, euclid and stars keeps the keys you hold.

## Home: the mode, the key and the tempo

Press **HOME** for page 1. It sets what belongs to the whole project:

- **KNOB 1** is the mode. Compose is LOOM-8 as this manual describes it, and the only mode for now: the song
  machine joins it in a later update.
- **KNOB 2** and **KNOB 3** are the key and the scale: the conductor's (the same as its own **KNOB 1** and **KNOB 2**),
  and they are written into every scene together: the key and scale are the project's. Hold **HOME** and press **REC** to undo a
  turn of either in every scene at once.
- **KNOB 4** is the tempo (hold **HOME** for tenths).

**A new idea** (where the build offers the song machine). The mode belongs to the project: a machine makes the starting
point, you then work it out in compose, and you go back to the machine to start a new idea. So when **KNOB 1** chooses
the song machine on a project that already has steps, locks, a player on a track, a generator's settings or machine
scenes, or whose sounds on tracks 1 to 4 you have changed (the machine puts its own there), or that you saved with
**SAVE** or loaded (the project LOOM-8 opens at power-on too), it asks first, with two rows:

- **NEW PROJECT** (the row it opens on: **SEL** takes it). A new project starts in the song machine, in the first free
  slot, with scene 1 made. With **AUTOSAVE** on, this project is saved into its slot first, unsaved changes and all (as
  autosave would; the row says "this one saved"); a project with no slot yet and unsaved changes is not left behind:
  **SAVE TO** a slot first. If the save fails (MEMORY FULL, a flash error, recording), nothing else happens. With
  **AUTOSAVE** off nothing is saved, as with Setup's NEW PROJECT: the slot keeps what you last saved with **SAVE**; with
  unsaved changes the row says "unsaved lost" and **SEL** asks LOSE UNSAVED CHANGES? first, as LOAD does (**HOME**:
  nothing changes).
  Load the old slot to come back to it, in compose. With no free slot it says so and nothing changes.
- **THIS PROJECT** goes back into the machine here: only the mode changes (the first time, scene 1 is made; your
  patterns and their locks, and the key and scale, are untouched). On a project with nothing in it but its sounds, it is
  the entry a new project has: the machine's sounds on tracks 1 to 4, and its scale and tempo.
- **HOME** leaves it in compose.

A new project with nothing made in it yet goes straight in, without asking. Entering a machine the first time makes scene 1 (hip hop) and has the
conductor follow track 2. On a new project, or an empty one whose scale you never chose by hand (**KNOB 3** here or the
conductor's scale), it also sets the scale to the style's usual one (hip hop: minor); THIS PROJECT with work in it never does, and the
key is never set for you. Each style you turn to after that sets the scale to its own usual one too (house: dorian),
while the scale is still the usual one of the style before it or of a style one of the machine scenes has, until you
turn the scale by hand: from then on the scale is yours and a style never changes it (a scale set by hand in a project
older than that rule, and no scene's style's, stays too).
The undo of a style change puts the scale back with it. That first entry, with either answer (THIS PROJECT too) or
none, cannot be undone with **HOME** +
**REC**, and it also drops the undo of whatever you did just before it (as a load does); turn **KNOB 1** back to
compose instead: the patterns are as they were.

**The fugue machine** (where the build offers it). **KNOB 1** then turns compose, song, fugue, in that order. Fugue
mode writes a four-voice fugue live: soprano, alto, tenor and bass on tracks 1 to 4, all from one generator, a subject
and its answers, then a development. Entering it the first time makes scene 1 a fugue scene: each of tracks 1 to 4
plays its voice, at the middle busy level (how many notes the voice plays) and entropy 20, the scene's Strictness 80
opening with an exposition, and the subject two bars long. No style is applied. The voices are a consort of winds and
organ, each its own sound: the soprano a soft brass (brass swell), the alto a brighter FM brass (fm brass), the
tenor a harmonium (bellows) and the bass the transistor combo organ (combo). A reroll, a load or a style's sounds never replace a fugue voice's
sound, nor set its volume to a style's mix, even for a voice you turned off on page 2; a sound you pick on page 2 stays
as you picked it. The conductor follows track 1 (the soprano). Tracks 1 to 4
become synths: a kit there is switched to a synth once, as the Engine page would do it (what it was ringing stops at
once), and its kit is gone from those tracks in every scene. Going back into fugue with THIS PROJECT switches an empty
kit you put on those tracks again in the same way.

A fugue starts in minor. Entering fugue on an empty project, a new project or THIS PROJECT, a scale you never chose by
hand (**KNOB 3** here or the conductor's scale) that is still major becomes natural minor (the raised 7th comes in at
the cadences and on V). Unlike the song machine, this happens for THIS PROJECT too. A scale you chose by hand stays,
and so does a scale other than major. Turn **KNOB 3** in fugue mode and that scale is yours from then on: going back
to compose and into fugue again, or the fugue starting over from its subject, never changes it. The fugue player
on a track in compose never touches the scale.

A new fugue starts at 60 BPM. Entering fugue on a blank or new project (the first entry, NEW PROJECT from the question,
or a blank project turned up through the song) sets the tempo to 60.0 when it is still the new project's 120 and you
have not set it by hand since the project was made or loaded. A tempo you set (**KNOB 4** here, or **SELECT**) stays,
and so does the tempo of a project you take into fugue with THIS PROJECT. A project you load keeps its tempo, unless it
is an empty project still at 120: entering fugue on it (it asks; THIS PROJECT) plays at 60, as a new one does. A fresh fugue project turned back
down to the song in place gets the blank project's tempo back. A fugue project is saved with its tempo.

A blank project (a new one, with no steps, players or locks, the sounds on tracks 1 to 4 as it came, and not saved by you)
enters the song (and then the fugue) with no question, and until you change something there (playing
and listening change nothing) it is still a fresh project: **KNOB 1** on to the other machine then makes it that
machine's project in place, as if you had come there straight from the blank project. No question, no second project
saved, and the same slot, either way round, so a blank project turned up to the fugue goes through the song without a
question, and back down again the same: the song has its kit and its drums again. Going down from a fresh fugue project to compose passes the song, so compose
then holds the song's untouched scene 1, and **KNOB 1** up again goes back to it without a question. A song or fugue
project just made with NEW PROJECT from the question is fresh in the same way. Once you have changed anything in the machine, or saved the project yourself
(**SAVE**, or SAVE TO a slot), the rule below applies: a project you saved is never replaced without a question. The
autosave alone doesn't count: a project you neither changed nor saved is still turned in place.

Between the song machine and the fugue machine **KNOB 1** always asks, as from compose. NEW PROJECT is the only answer
(**SEL** takes it): a song project keeps its song scenes, and a fugue project its fugue scenes, so the line under it
says "song scenes stay here" or "fugue scenes stay here". From compose into fugue, THIS PROJECT is offered only while
the project has no machine scene yet (scene 1 is made then), or when every machine scene it has is a fugue scene (a
fugue project you took back into compose). A fugue scene is one where at least one of tracks 1 to 4 plays the fugue's
voice and the others are off: a fugue with a voice you turned off on page 2 is still a fugue scene, and THIS PROJECT
takes it back with that voice still off. A scene with a fugue voice beside a song player on tracks 1 to 4 is a mixed
scene: neither machine's THIS PROJECT is offered while the project has one ("mixed scenes here"). A scene with all of
tracks 1 to 4 off belongs to neither machine: it never keeps either THIS PROJECT away. A song project's
scenes keep it to NEW PROJECT ("song scenes stay here"), and so does a kit on tracks 1 to 4 that is in use: steps or
locks in any pattern, a player on the track, or a generator's settings ("kit in use here"), since it would play on the
synth. THIS PROJECT into fugue sets FOLLOW to track 1, as the first entry does. The same goes the other way: from
compose into song, THIS PROJECT is not offered while any machine scene is a fugue scene ("fugue scenes stay here"), so
neither machine plays over the other's scenes. While the question is up, **KNOB 1** keeps turning through the modes, and back to the mode you are in closes it.

In a machine scene the **Players** pages of tracks 1 to 4 show the knobs of the player the scene plays (the arp lead's
on track 4), whatever player the track itself keeps for compose.

Press **HOME** again for Arrange and again for the Song page; one more press brings you back to page 1. From another button, **HOME** opens the HOME page you used last. **SEQ** has
Arrange and Song too, as its pages 3 and 4 after Steps and Bar: turn **SELECT** from Bar. Either way the page stays
with the button you came from, so **SELECT** turns through that button's pages.

### The song machine's page 2 (where the build offers it)

In the song machine HOME has two pages: page 1 above (**ALGO** there is the scene's style) and the **Machine** page.
The song machine works in scenes, not patterns: scenes 1 to 11 are the **black keys** on both HOME pages, and each
holds its four tracks' settings (track 1 the drums, a kit; 2 the bass; 3 the chords; 4 the lead).

- A **black key** picks its scene. While playing it changes at the next bar line: the strip at the top of page 2 shows
  the scene playing (filled), the scenes in use (framed) and the one coming ("next" under it); its key blinks. Stopped,
  it changes at once. A black key with no scene behind it makes one from the scene playing: the same settings, new
  seeds (it says NEW), so it is a variation, not a copy. Hold **HOME** and press **REC** to undo it while another scene
  plays (before it comes in, or after you left it); once it is the scene playing, undo leaves it as it is, as with any
  scene playing.
- The **white keys** play the track **ALGO** picked, over its player, as keys play along with the players elsewhere
  (**OCT** shifts them); on track 1 they play the kit's sounds.
- On page 2, **ALGO** picks the track, 1 to 4. The knobs set that track in the scene playing, and only there: each scene
  remembers its own.
  - **KNOB 1** is its sound (the knob is labelled with its engine): the track's own, or a preset, engine by engine (each engine's presets, then the user presets
    saved from it); on track 1 the kits (the factory kits, then the ones you saved). The scene loads it when it starts
    and, for the scene playing, at its next bar line (stopped: at once). A style turned on page 1, and the undo of a
    sound or a style, load at the bar line the same way; a scene cued for that line loads its own instead, and if the
    cue is taken back the change loads at the following line.
  - **KNOB 2** is its player (the players that kind of track offers; on a baked track, live again at the bar, as above).
  - **KNOB 3** is its speed: 1/4x to 4x for stars and nebula, 1/2x to 2x for Bass, Chords, Groove and the arp lead (times
    the style's lead grid); "-" for a player with one speed (off, the steps).
  - **KNOB 4** is its entropy, 0 to 100: how much the player varies from loop to loop ("-" where it has none).
  Each knob's turns are one undo step (Hold **HOME**, press **REC**): it puts that track back in the scene it was turned
  in, whichever scene plays now.
- The rows under the strip show each track's sound, player and speed ("baked P3" for a baked track).
- **SEL** on page 2 has REROLL TRACK (new seeds for ALGO's track: a new take of the same settings), REROLL SCENE (all four)
  and BAKE SCENE TRACK (see Players), in Deep Hauser and BeatNick SIGNATURE (below), then the scene's and the project's
  actions. A reroll is one undo step.
- CLEAR SCENE clears a scene's machine settings with it; COPY SCENE and PASTE SCENE copy them (seeds and all, so the copy
  sounds the same). A bake waiting or recording in that scene is lost first (BAKE LOST).

Elsewhere (the Engine page and the others) the keys do what they always do.

### The fugue machine's pages 1 and 2 (where the build offers it)

In fugue mode HOME's two pages are the fugue's, and so are they in song mode on a fugue scene (at least one of tracks
1 to 4 plays a fugue voice and the others are off). On page 1, **ALGO** is the scene's Strictness, 0 to 100 in steps of 5
(80 to start), shown under the key and scale as "strict 80" with its band's word: strict (80 and up: the subject and
its answers exact), imitative (50 to 79: the theme's head exact, its tail bends), free imitation (20 to 49: the entries
come and go) and free (under 20: free counterpoint, each voice its own line). The header reads "S1>strict 80". A run
of turns is one undo step, and the change is heard from the next bar the fugue builds. There is no style in fugue mode:
**ALGO** never changes a sound or a player, so a voice you turned off stays off.

On page 2 the rows are the voices, **S A T B** (soprano, alto, tenor, bass: tracks 1 to 4), and **ALGO** picks one.
**KNOB 1** is its sound and **KNOB 2** its player, as in the song machine: a voice set to another player (Stars, say)
leaves the fugue, and the other voices keep their registers. **KNOB 3** is **BUSY**, the voice's
busy level (how many notes the voice plays): low, mid or high, never a tempo (the theme's entries always play as
written). **KNOB 4** is its entropy. A voice that plays the fugue again after you took it out (its player back to the
fugue) takes its own sound's volume again, as every fugue voice does. **SEL** offers REROLL VOICE for the alto, tenor
and bass: new seeds for that voice's free lines (the theme and the soprano stay as they are, unless that voice leads
the fugue: see NEW THEME below), one undo step. The soprano's seed is the theme's, so it has no reroll; REROLL SCENE
and BAKE SCENE TRACK are not offered in a fugue scene.
The **white keys** play the voice **ALGO** picked, over the fugue, which does not hear them.

**NEW THEME** (in **SEL** on page 2, for any voice) writes a new theme: new seeds for all four voices, and the scene
starts with its exposition again. While playing, the change comes at the next bar line: the voice that enters first
plays the new subject alone, then the others enter as in any exposition, and the other tracks keep counting their bars.
One undo step brings the old theme back from the next bar the fugue builds; the fugue goes on from where it is, without
starting again. Redo is NEW THEME again: the new theme's exposition starts at the next bar line. The theme belongs to
the voice that leads the fugue: the soprano on track 1, or, when track 1 plays something else, the lowest track that
plays the fugue (the alto on track 2, say). NEW THEME changes it, and **PRESETS** on the soprano's Players page leaves
the soprano's seed as it is ("the theme's"). With the soprano out of the fugue, the leading voice's **PRESETS** or
REROLL VOICE gives it a new seed, and that changes the theme too.

**The form, and the da capo.** A fugue opens with its exposition: the voice the theme puts first (its seed decides
which of the four) plays the subject alone, then the others enter one at a time, each with the subject or its answer
(a 4th or 5th away), one theme length apart: 4 bars in all when the theme is 1 bar long, 8 when it is 2. Then the
development runs in cycles of 8 slots of one theme length each (episodes, entries in other keys, a cadence). At the
end of every cycle the fugue tosses a coin, drawn from the theme's seed (so playing the scene again from its start
gives the same tosses): it goes on into the next cycle, or it plays its cadence and starts over, da capo: the
exposition again, one voice alone, then a new cycle. So a da capo comes on average every second cycle, and nothing
chooses it by hand. A black key's development scene (below) da capos into a full exposition too.

Every cycle writes its free voices anew: the subject, its answers and the countersubject come back where the form puts
them (note for note at a Strictness of 80 or more; below that the theme can bend a little differently around the new
lines), and the voices around them (the episodes' lines, the free counterpoint, the bass's roots, the cadence's other
voices) are new counterpoint in each cycle, and in each exposition after a da capo. The opening exposition and the
first cycle are the same as ever, and playing the scene again from its start plays the same music again.

In fugue mode a **black key** with no scene behind it makes a development scene from the scene playing: the same theme,
new seeds for the alto, tenor and bass, and the scene opens with the development (an episode) instead of an
exposition, with no voice waiting to enter: at most one voice rests in its first bar, as an episode leaves one free.
On the Song page each slot starts its scene's fugue from the beginning, even after a slot of the same scene, so the
second pass plays like the first; a slot shorter than the exposition never gets past it, and the first voice starts
alone again at each slot. So give a scene that opens with an exposition a slot of at least its exposition's length (4
bars when the theme is 1 bar long, 8 when it is 2) to hear every voice enter, and longer (16 bars at 2, say) to hear its development;
a black key's development scene needs no such length.

**BAKE FUGUE** (in **SEL** on page 2, while playing) records the fugue as it plays into patterns, every live voice at
once, so you can keep a passage you like. It waits for the next stretch of the development that loops well, 4 bars
from the middle of a development cycle (slots 5 and 6 when the theme is 2 bars long, slots 5 to 8 when it is 1 bar).
If those 4 bars would loop with two voices moving in parallel fifths or octaves from their last bar back into their
first, it takes the first later 4 bars that loop cleanly instead, starting at the latest in the cycle's last bar (up to
3 bars later when the theme is 1 bar long, 7 when it is 2, so their last bars can be the next cycle's first ones), and
never reaching into a new exposition. The screen says
"BAKE AT BAR n" for the bars it chose, n counting the scene's bars as they play. If none loops cleanly, it says NO
CLEAN WINDOW and bakes nothing: press it again later, in the next cycle. When those 4 bars have played, each
voice plays them from a pattern of its own track, over and over, the same notes as you heard. Each voice needs a free
pattern on its track; if one has none and an undone bake (below) keeps a pattern on that track, the undone bake's
patterns are freed first, but only when the bake can go ahead; otherwise PATTERNS FULL (or the reason it cannot go
ahead) and nothing changes, the undone bake's redo kept. A voice whose player cannot run there (a kit
on its track) refuses it: NOT PLAYING and the track. It also says BAKING ("one at a time") while another bake waits or
records; NOTHING TO BAKE ("no voice live") when no voice plays the fugue live, every one baked already (as just after
an undo of a bake, until its bar line); NO WINDOW ("the fugue has no cycle") when no development cycle comes to take
the bars from; and TOO LATE ("press again") when the bars it chose began while it was looking. A scene change or a
stop while it waits or records loses the bake
(BAKE LOST). So does anything that changes which bars are the right ones: the fugue starting over (NEW THEME, its
redo, or a song slot that repeats the scene before the bake's bars come), or THEME, KEY, SCALE, the voices, Strictness,
ENTRY or the theme's seed changing (BAKE LOST, "the fugue changed"). On the Song page, bake on a slot long enough to
reach those 4 bars. One undo step brings all four voices back live at the next bar line (redo bakes them again), and
**KNOB 2** on one baked voice brings that voice alone back live. An undone bake keeps its patterns only while its redo
can still come: a new bake landing, a BAKE FUGUE that finds no other free pattern, or any other change that has an undo
of its own, empties them again (at the bar line where the voices come back live, if they still play until then; a save
before that line brings the voices back live at once), so undone bakes never use up the patterns. A save ends the redo
too, the autosave included: the project saved holds the patterns as they were before the bake, and so does every load of
it. So while you play, the redo lasts until you save; stopped, until the autosave, about 3 seconds after your last
touch. A save that fails (NOT SAVED, MEMORY FULL) keeps the redo, and the patterns with it. The baked notes never move
with the conductor: what you heard is what plays.

### The song machine's styles

Each machine scene has a style, set with **ALGO** on HOME page 1: hip hop, new wave, goth, house, trance or techno.
A style is what the scene's players play from: the genre's standard drum patterns (four families each, with a
variation bar and a fill), its bass rhythms, its chord progressions and its kind of lead, and the sounds it uses.
When a scene gets a style (you turn **ALGO** to it, or the first machine scene is made, as hip hop), its four tracks
get the style's sounds and players: track 1 the style's kit, tracks 2 to 4 a bass, chords and lead preset, and the
players Groove, Bass, Chords and the arp (none for Berlin techno, which has no lead). Each style (and some families)
has a small pool of two or three fitting presets a part (trance's bass is its pumped sub alone: the pump is that
preset's), and the scene's seed picks one, the same seed that picks the drum family: a new scene (a black key),
**REROLL SCENE** or track 1's **SEED** on the Groove page can give another in-style sound, at the next bar line while
playing, and its undo gives the sounds back with the seeds. While a phrase plays another family (high entropy's
excursion), a reroll's sounds come from that family's pool until the drums move on. **REROLL TRACK** on track 2, 3 or 4 changes that track's notes, not its sound (the pick follows track
1's seed). Turning **ALGO** to another style moves only what still holds one of the style's own (any of its pool's
presets the seed picked): a sound or a player you chose on page 2 stays, even one of the pool's presets, through a
reroll, a new seed or a style, and a baked track keeps its bake. Loading a project (or the one the FM-1 opens at
power-on) gives each machine scene its seed's picks at once, before **PLAY** (a project saved before the pools plays
them from its first bar), and a family pinned on the Groove page while the scene is stopped brings that family's
sounds at once. A turn of **ALGO** through
the styles is one undo step (hold **HOME**, press **REC**): the style and the four tracks' sounds and players as they
were.

The style also mixes its sounds: each style sound comes in at the style's own volume (the Play page's **VOLUME**: house
plays its lead quieter than the preset's own, trance its supersaw louder), so the kick, bass, chords and lead sit in the
balance the genre usually has, and the style kits are balanced key by key. A sound you choose on page 2 that the style
does not give that track plays at its own volume. A volume you change on the Play page stays, as any edit does.

The scene's seed picks one of the style's families, among those whose tempo range holds the project's tempo times
the groove's speed: hip hop at 90 BPM plays boom bap, at 140 trap or drill, and at 140 with the groove at 1/2x boom bap
again (half time). At a tempo no family's range holds, the nearest one plays. Trance's breakdown and build plays only
where the scene pins it. The families that need the acid engine (classic trance, minimal techno) are left out of a
build without it.

The pools (a family named has its own; the acid presets only where the acid engine is built):

| Style | Bass | Chords | Lead |
|---|---|---|---|
| hip hop | finger bass, round sub | mellow ep, rayon, bellows | breath lead, reed lead, knit pluck |
| hip hop trap and drill | trap bass, round sub | dusty pad, ribbon, glass pad | temple bell, glass bell, toy keys |
| new wave | finger bass, dx bass, slap | brass swell, fm brass, ribbon | soft lead, combo, knit pluck |
| goth | finger bass, rubber, reese | ribbon, dusty pad, rotor pad | koto, soft lead, glass bell |
| house | finger bass, dx bass, rubber | house stab, mellow ep, organ stab | soft lead, acid lead, marimba |
| house deep | round sub, finger bass | mellow ep, dusty pad, glass pad | (the style's) |
| house jacking | acid line, acid, rat acid | (the style's) | (the style's) |
| house garage | organ bass, dx bass, garage sq | organ stab, house stab, gospel | (the style's) |
| trance | pumped sub | supersaw, house stab, ribbon | knit pluck, rayon, koto |
| trance classic | acid line, rat acid, devilfish | (the style's) | acid lead, squelch |
| techno | round sub, reese, dx bass | house stab, dusty pad, organ stab | glass bell, temple bell, soft lead |
| techno berlin | round sub, reese, pumped sub | (the style's) | (the style's) |
| techno minimal | acid line, dub acid, rat acid | (the style's) | marimba, glass bell, toy keys |

| Style | Its tempo | Families (tempo) | Kit |
|---|---|---|---|
| hip hop | 90 | boom bap, break (70–100), trap (130–150), drill (140–145) | Corduroy |
| new wave | 122 | synth-pop, rock, compurhythm, motorik (110–140) | Lurex |
| goth | 118 | coldwave (100–120), goth rock (115–140), tribal (100–140), motorik (110–135) | Crepe |
| house | 124 | chicago, jacking (118–128), deep (110–125), garage (118–130) | Jersey |
| trance | 138 | uplifting (134–140), classic, driving (130–140); the build (pinned) | Chiffon |
| techno | 128 | detroit (120–135), rolling (125–138), berlin (128–138), minimal (122–128) | Kevlar |

The style kits are among the factory kits in a build with the song machine. Jersey, Chiffon and Kevlar use the 909
cymbals of the resource region; where it has not been written, a scene gets their twins (Jersey syn, Chiffon syn,
Kevlar syn) with LOOM-8's own hats instead; the KIT list offers the twins only while that region is missing. Two factory presets came with the styles: **trap bass** (knit, an 808: trap's
gliding bass) and **supersaw** (knit: trance's pad).

### The signature track (Deep Hauser and BeatNick)

In Deep Hauser and BeatNick a song plays its percussion on the build's own sound pack: Fiber Art in Deep Hauser,
PhotoSynthesis in BeatNick. Track 1 keeps the style kit's kick, backbeat, hats and crash; the style's percussion lanes
(its rim, shaker or tambourine, cowbell and toms) play the pack's kit on track 5, which has its own level, pan, FX
sends, filter and mute.

- The first time a project goes into the song machine, track 5 gets the pack's kit (Fiber Art or PhotoSynth) and
  **SIGNATURE** comes on, if track 5 is free: no player, no steps, no locks, and its sound a factory preset you have not
  changed (a new project's track 5 is free). A track 5 you use is left as it is, and SIGNATURE stays off.
- **SEL** on page 2 has **SIGNATURE** ("on: track 5" or "off"), for the whole project: **ALGO** turns it on (right) or
  off (left). Off, the style kit on track 1 plays its own percussion again (a scene whose track 1 you baked with
  SIGNATURE on keeps its baked percussion in track 5's pattern); track 5 keeps the kit. On again with the pack's kit
  still on track 5, it comes on whatever track 5 plays. Turned on while track 5 holds another sound that is in use (or
  with two kits on other tracks besides track 1: the FM-1 plays three kits at most), it says TRACK 5 IN USE and stays
  off. Loading another kit on track 5 sends the percussion back to track 1 too.
- The pack's sounds play one at a time from the drums: one stitch, one snip, one click; one shutter release, one
  half-turn of the crank. The held bursts and trains come from a key you hold or a step on track 5.
- Which sound plays what, by the style kit's key:

  | Style kit key | Deep Hauser: Fiber Art (track 5's key) | BeatNick: PhotoSynth (track 5's key) |
  |---|---|---|
  | rim (8) | the wooden needles (7) | the rangefinder's leaf shutter (2) |
  | shaker or tambourine (9) | the fast scissors (4) | the motor winder (6) |
  | cowbell (11) | the metal needle (8) | the flashbulb (4) |
  | toms (6, 7) | the heavy and the sharp punch (5, 6) | the speedlight and the thumb lever (3, 5) |

  These stay on track 1: hip hop's trap and drill on keys 6 and 7 (the 808 and its ticks), goth's tribal toms, techno's
  keys 7 and 8 (the rumble and the rim), trance's snare roll, and every fill's toms. Hip hop and new wave play little
  percussion, so you hear little of the pack there.
- **BAKE SCENE TRACK** on track 1 of a scene with SIGNATURE on also bakes the pack's percussion into a free pattern of
  track 5, which that scene then plays, as track 1 plays its own. That pattern starts as a copy of track 5's pattern in
  the scene, its steps and locks repeated over the bake's loop, so your own steps on track 5 go on playing with the
  percussion on top. **KNOB 2** turning track 1's player back on, or the bake's undo, puts track 5 back on the pattern it
  had in the scene. The copy is the pattern as it is when you press **SEL**; a BAKE TO NEW PATTERN's undo still
  waiting for the bar is done then, first. Until the bake lands, track 5's pattern in that scene cannot be edited, and
  no other pattern of track 5 picked there: its steps, locks and tricks, its knobs (with **REC** held its QUANT; REC's
  other settings still turn), **SEQ** + Bar's bar jumps and loops, and its pattern actions say BAKING, and so does
  starting a take on track 5; a take already running records nothing on track 5 meanwhile, and says nothing. Where
  that copy cannot be made, nothing is baked and the scene plays on as it did: PATTERNS FULL (no free pattern on track
  5), LOCKS FULL (fewer lock lanes free than its locks need; track 1's bake leaves those for it and takes what is
  left), or NOT BAKED when the loop cannot repeat track 5's pattern (steps other than a sixteenth, a loop inside the pattern, a groove
  amount, a length the loop is no multiple of, or, repeated, an A:B condition, a skip, a jump or a key's own hit
  settings).
- A project saved here plays in another build with its percussion on track 1, as before, except in the scenes whose
  track 1 you baked with SIGNATURE on: there the percussion stays in track 5's pattern, and an un-bake of track 1 in that
  build leaves track 5 on it (the pattern track 5 had before is known only here).

Algol and the Loom-Roman Edition have no sound pack and no signature track: their songs play the style kits as they
are. A Deep Hauser or BeatNick project opened in Algol keeps its songs, fugue and notes, but Algol turns its SIGNATURE
off (the percussion back on track 1's style kit), and an Algol save keeps it off: turn it on again on page 2 when the
project is back in Deep Hauser or BeatNick. The Loom-Roman Edition turns SIGNATURE off the same way.

### Machine scenes in compose (where the build offers the song machine)

A machine scene stays a machine scene when you turn **KNOB 1** back to compose: its tracks 1 to 4 go on playing its
players with its sounds, seeds and speeds, so the song sounds the same. Such a scene holds no pattern on tracks 1 to 4:
their patterns are not heard there, whatever the player (off, the arp lead too), and their locks are not applied (a lock
held when the scene starts goes back to the knob); a baked track plays its baked pattern.
Tracks 5 to 8 play their patterns in every scene, as always.

- **Steps** and **Bar** on track 1 to 4 of a machine scene say "machine scene: bake to edit" with the scene and its
  player ("S3 T2: bass"). Its keys, knobs and pattern actions write nothing (MACHINE SCENE, bake to edit); **SEL** offers
  BAKE SCENE TRACK; the knobs are blank. Holding **SEQ** on Steps the keys still play the track, a kit's black keys still
  pick and play its sounds, and on Bar **SEQ** + black keys 1 to 4 still jump. Once baked, the track's pattern is an
  ordinary pattern there: edit it as any.
- **Arrange** shows a machine scene's style over its number (in place of "scene"), and on tracks 1 to 4 its players
  (GROOVE, BASS, CHORDS, ARP) where a pattern and its bar would be; the machine scenes in the scene grid have their
  own colour.
- The **Song** page shows a slot naming a machine scene with its number and bars small and its style under them; the
  slot picked or playing is filled. The song chains scenes 1 to 32 as always, machine scenes or not: each plays with
  its own players.
- COPY SCENE and PASTE SCENE carry a machine scene's settings, seeds and all (the copy sounds the same); CLEAR SCENE
  clears them (its baked patterns stay, as patterns). A white key's new scene from a machine scene is such a copy too
  (scenes 1 to 11); scenes 12 to 32 are compose's only: a copy there has the patterns alone.
- When the conductor FOLLOWs the steps of track 1 to 4 in a machine scene, the chord changes once a bar of that track
  (two bars at 1/2x, half a bar at 2x), from the bar's first note: the fifths, pickups and passing notes inside it keep
  the chord. A baked Bass gives the very chords the live one gave, their colours (sevenths, suspensions) and Change
  Density's passing chords too: the Chords and the arp lead play as they did over the live Bass. A bar whose first bass
  note you edited to another root gets that note's plain triad of the scale instead. A FOLLOW track 5 to 8, and any
  track in a compose scene, sets the chord with every note, as always: for chord changes inside a bar, FOLLOW a compose
  scene's bass (scenes 12 to 32).

## Arrange, scenes and the song

Press **HOME** until Arrange shows (page 2). Each row is a track, showing its pattern and a playhead, with a small meter at the left of what it
plays (for COND and THROW, the meter lights while one of their steps plays). Muted tracks are dimmed. The scene
number is at the right. When a scene is cued, the next scene's number appears beside it with the beats until it
starts, and its key blinks.

The 16 white keys are scenes 1 to 16. Press **OCT+** to put scenes 17 to 32 on them, and **OCT−** to go back. The
dots at the right show all 32 scenes, with a mark beside the rows the keys hold now, and the keys follow the scene
playing.

- When stopped, pressing a scene key switches at once.
- When playing, the scene starts at the next bar line. Press its key again to switch at once, or press the
  playing scene's key to cancel the cue.
- Set **SEL**'s SCENES SWITCH to "pattern end" to make a key wait for the end of T1's pattern instead. The tracks
  can have different lengths and drift apart, so T1's pattern sets the scene's length (up to four bars on a
  64-step T1).
- **SEL**'s COPY SCENE copies the scene playing. Switch to another scene and PASTE SCENE makes it the same again:
  its patterns, mutes and the conductor's key. While playing, it is heard at the next bar.
- Turning **PRESETS** cues the next scene for the next bar in the same way. It steps through the scenes you've made
  and skips the empty ones, so a turn never makes a new scene.
- Pressing an empty scene's key turns it into a copy of the scene playing.
- Hold a white key for a second to clear that scene. The playing scene keeps going while LOOM-8 asks you to
  confirm. Holding an empty scene's key does nothing.

The black keys mute. Keys 1 to 8 mute the tracks, 9 the conductor and 10 the throws. A kit track's black key mutes
it when you let go. Hold it instead and press white keys 1 to 11 to mute that kit's sounds one by one (lit means
playing), in this scene. Each kit has its own sound mutes, for the first four kit tracks, and the row shows how
many are off. A muted sound still drives the pump, and its key still plays when you press it. To change scenes from
any page, hold **HOME** and turn **PRESETS**.

<img src="img/screen-song.png" width="240" alt="The Song page: S1, S1 and S2 in a row, four bars each, looping" title="The song">

The knobs on Arrange:

- **KNOB 1** sets the tempo (hold **HOME** for tenths).
- **KNOB 2** sets the groove type: swing, lilt, weave, stretch, drunk, jitter, accent, lazy, push pull, sway or
  swell.
- **KNOB 3** sets the selected track's groove amount, from −99 to 99.
  With the swing groove, the amount is the MPC's swing percentage (50 % straight, 66 % the triplet feel) as
  MPC % ≈ 50 + amount ÷ 4 (measured: the second sixteenth of each pair 12 × amount ÷ 99 ticks late, 24 ticks a
  sixteenth):

  | swing amount | 0 | 20 | 40 | 60 | 63 | 80 | 99 |
  |---|---|---|---|---|---|---|---|
  | MPC % | 50 | 55 | 60 | 65 | 66 | 70 | 75 |

  So MPC 58 % is about 32, 66 % about 63; 75 % is the most it swings.
- **KNOB 4** sets the selected track's pattern in this scene ("T2 PAT"). **ALGORITHM** picks the track, and while
  playing, the new pattern comes in at the track's next bar line. This lets you set a scene's patterns, track by
  track, without leaving Arrange.

The click is on **REC**'s knobs.

Turn **SELECT** for the Song page. Press a white key to add that scene after the selected slot (press **OCT+** for
scenes 17 to 32). The knobs move to the new slot, which plays as many bars as the one before it (the first slot
plays four).

- **KNOB 1** picks the slot.
- **KNOB 2** changes its scene.
- **KNOB 3** sets how many bars it plays, 1 to 64. A bar is always 16 sixteenths, whatever the patterns' lengths,
  so a 64-step pattern takes four bars.
- **KNOB 4** sets whether the song loops or stops at the end. A song that stops ends at its last bar line: nothing
  of the bar after it plays.

Press **PLAY** on the Song page to play the song from the selected slot; **SEL**'s PLAY SONG plays it from the
top. As the song plays, a bar along the bottom of the playing slot fills up over its bars. **SEL** can also insert
the scene playing (INSERT SLOT), repeat the selected slot right after itself (DUPLICATE SLOT), delete a slot or
clear the song.

## The aux tracks

Turn **ALGORITHM** past T8. Each aux track has its own page under **EDIT** and its own steps under **SEQ**.

<img src="img/screen-fx1.png" width="240" alt="FX&#x27;s FX I page: the delay at 1/8 (its time a note value), with fine, repeats and tone" title="An effect"> <img src="img/screen-fx2-hall.png" width="240" alt="FX&#x27;s FX II page: the reverb in its hall mode, with size, decay, tone and damp" title="The reverb, hall">

- **COND** (the conductor) has key, scale and link (an instrument track that also plays the conductor's keys).
  Play a chord on its keys and the tracks that follow move to it. Its steps hold the chords you played: press
  **SEQ** and a white key. Set the track scale to 4 so each step is a beat, or to 16 for a bar. Page 2 is the
  routing: black keys 1 to 8 toggle a track. Its **SEL** list sets how each track follows: **no**, **diatonic**
  (moves by the chord's scale degree), **transpose** (the same distance in semitones), **harmony** (each note snaps
  to the nearest tone of the chord itself) or **ch. deg** (the note's place in the scale picks a chord tone:
  root, third, fifth, ... cycled, kept in the note's octave). The last two are harmony. The conductor's
  Engine page shows the chord it hears beside the degree. Drum tracks never follow.

  Page 3, **Follow**, takes the chords from a track instead. Press that track's black key (press it again to turn
  it off), or turn **KNOB 1**. Each note the track plays sets the chord (all its notes on a step, or the keys
  held, so a chord part sets the whole chord and a single note sets its triad), so a chord part or a bass line can
  lead the others. The note's place in the scale counts for the degree, not its octave, and the other tracks move
  the nearer way: in C major, a G takes them down a fourth and an F takes them up a fourth. A single leading note
  is taken as the root of its diatonic triad (in C major, C gives C E G, G gives G B D). The leading track plays as
  written and follows nothing, and it still leads when muted. A track whose player generates (Constellation,
  Nebula with its drone, Euclid set to replace) leads with the notes its player plays, muted or in a fill too (but
  Nebula's drone doesn't lead during a fill), all the notes that start together making the chord; Euclid set to overlay leads with its steps, not its pulses.
  (Changed: such a track used to lead with the steps under its player, which don't play, so a track whose steps
  were empty never moved the chord.) While a track leads, the conductor's own steps rest,
  but its keys still change the chord until the leading track's next note. A kit has no notes, so it can't lead.
- **THROW** (the throws): the keys fire the throws, on the drum tracks from the lower octave and on the melodic
  tracks from the upper one. Octave takes
  them up. A step writes the last throw you played. **KNOB 1** is latch: with it on, a key toggles its effect.

| Key of the octave | Effect |
| --- | --- |
| white 1 | mute: silences the group |
| white 2 | stutter: a fast loop from where the throw starts |
| white 3 | repeat: a slow loop |
| white 4 | echo: the loop repeats and fades |
| white 5 | build: a fill that builds |
| white 6 | floor: four on the floor |
| white 7 | jumble: a random fill |
| black 1 | warble: high-passed drums, vibrato on melodic notes |
| black 2 | pan: the sounds move across the field |
| black 3 | octave: drums an octave up, melodic tracks an octave down |
| black 4 | chop: short notes |
| black 5 | ring: long notes |

  When you let go of a loop throw (stutter, repeat, echo), the track comes back in time, at the step it would have
  reached if it had never looped. Set LOOP THROWS to "drift" in Setup's **SEL** list (**GLO**) and the track stays where
  the loop left it instead, out of step with the others until a scene or the transport sets it straight.

  You can also throw from any track: the last page of **FX**, Throws, has the same keys and the latch.

- **FX I** and **FX II** are a send effect each: chorus, delay, lofi or reverb, each with four knobs. To
  reach them from any track, press **FX** and turn **SELECT**. **PRESETS** picks the effect. **SEL** has its
  high-pass and low-pass and, on FX I, the send into FX II. On a delay it also has **PING WIDTH**: how far apart
  the echoes bounce, from hard left and right at 127 (a new project's) to the centre at 0. In a new project the high-passes keep the lows dry: the
  echoes start at about 130 Hz and the reverb at about 230 Hz. The keys play the track you were on. If you turn to
  FX I or FX II with **ALGORITHM**, **EDIT** has the same knobs.

| Effect | Knobs |
| --- | --- |
| chorus | rate, depth, feedback, width |
| delay | time, fine, repeats, tone (how bright the repeats are); in **SEL**'s list, ping width |
| lofi | rate, bits, smooth, width |
| reverb, plate | size, motion, tone, damp (how fast the tail darkens) |
| reverb, the other modes (lush too) | size, decay, tone, damp |

  The effects return only the sound they make. The track's own sound stays on the track.

  The delay's time is a note value of the tempo, one per click: 1/32, 1/16T, 1/32D, 1/16, 1/8T, 1/16D, 1/8, 1/4T,
  1/8D, 1/4 and 1/2. Fine moves it up to 25 % either way. The delay holds half a second, so a longer time is halved
  until it fits, and the knob shows what plays: at 100 BPM a 1/4 shows "1/4 as 1/8". A 1/2 plays whole only at the
  fastest tempos: from about 180 BPM with **fine** down. Projects saved before the note values (and their arp speeds) load at the same times.

  The phaser is gone (since 2026-11-04): a project saved with it loads with the chorus, at the chorus's knobs.

  The reverb has eleven modes, and **PRESETS** steps through them after the lofi. **plate** is LOOM-8's own.
  Nine come from the PlayStation's sound chip, the reverbs its games used: **room**, **studio S**, **studio M**,
  **studio L** (small, medium, large), **hall**, **half echo**, **space echo**, **chaos echo** (it almost never
  stops) and **one echo** (a single repeat). **lush** is a smooth, wide plate based on Jon Dattorro's, and a new
  project starts with it.

  The console modes keep their grain: they run at half the sample rate, as lush does. On these, **size**
  stretches their delays, from small and metallic at 0 to the console's own at the top, which is where a newly
  chosen mode starts. **decay** sets how long the tail lasts, with the console's own in the middle. **tone**
  darkens the tail below the middle and thins it above. **damp** softens the reflections. Changing the mode
  empties the reverb for a moment. On **lush**, **size** also lengthens the gap before the tail, and **damp**
  darkens the tail as it fades. Only FX II has the reverb. FX I has the delay's memory in its place.

## Mix and master

Press **GLO**. The Mix page shows a meter for each track. Each black key picks its track: tap it to mute or
unmute the track, or hold it to solo the track until you let go. Hold several to solo them together. Each one you
let go leaves the solo, and letting go of the last one brings the mutes back as they were. Tap a black key twice
and its track stays soloed after you let go (**SOLO** at the right of the meters), on every page, until you tap a
track's black key on Mix again or mute a track elsewhere; then the mutes come back. A muted track's meter still
moves, in grey, while its steps go by, so you can tell it from an empty track. The knobs are the sends
to FX I and FX II, the pan and the level. A drum track's sends are set per key, on **FX**, Sends.

Turn **SELECT** for more pages:

- Master EQ: low, mid and high (64 is flat).
- Master color (see below).
- Master out: the drums' level, the melodic tracks' level, the compressor and the pump. **SEL** on these pages lists
  their knobs, page by page, with what the pump follows, its release and accent, and the master level.

<img src="img/screen-setup.png" width="240" alt="Setup: where the tempo comes from, the clock, MIDI notes, the USB audio level, autosave, the theme and Bluetooth audio; knobs lights, clock, notes and theme" title="Setup">

On Setup, the knobs are the lights, the MIDI clock (internal, receive or send: see MIDI below), sending MIDI
notes (on to start with) and the theme (blueprint to start with, b/w or tape deck). The page also shows where the tempo comes from (LOOM-8, or a MIDI clock coming
in), the USB audio level, the autosave and Bluetooth audio (see Bluetooth below). A
release ends here; a test build has one more page, Debug, with the version, the clock the FM-1 runs at (stock, or 396) and its flash chip's ID. **SEL** on Setup has the FM-1's own settings, in three groups: Bluetooth audio (BT
AUDIO, AUDIO DEVICE), USB and MIDI (the USB audio level, CLOCK, NOTES, CC IN, CC OUT,
SCENES OUT), and LOOM-8 (LIGHTS, THEME, AUTOSAVE, LOOP THROWS). The theme belongs to the FM-1, not the project:
loading a project keeps it. So do all of Setup's settings: they belong to the FM-1, and every project you load
or start keeps them as you left them. On every page, the header shows the scene playing ("S3") before the
tempo. You'll find the projects on **HOME**'s **SEL** list and the count-in on **REC**'s knobs.

**LFO** (after Master out) is the shared LFO. The project has one, and it moves the tracks you give it, so a
single sweep can open the filters of a few tracks together, or breathe across a 16-bar section of a one-bar loop.

- **KNOB 1**: the shape (off, sine, triangle, saw up, saw down, square, random).
- **KNOB 2**: the rate, from 16 bars to a sixteenth in time with the tempo, or 0.02 to 10 Hz free.
- **KNOB 3**: how much, in either direction.
- **KNOB 4**: what it moves: cutoff, resonance, pitch (up to 12 semitones), pan, volume, the FX I or FX II send,
  or the character's amount.

Black keys 1 to 8 pick the tracks it moves (they light up). The LFO restarts from its beginning when PLAY starts,
so a long sweep lines up with the bars. On a kit it moves every sound, or just one: white keys 1 to 11 pick the
sound (a hat's pitch, the snare's send), and white key 12 goes back to every sound. The character's amount is the
whole kit's.

**Master color** gives the whole mix a colour after the EQ. **color** picks it, and **amount**, **tone** and
**mix** shape it.

- **tape** is worn tape: a slow wow and a quick flutter on the pitch (more as you raise the amount), soft
  saturation and a gentle roll-off of the top (tone sets where it starts, 1.5 to 18 kHz).
- **sampler** is an old sampler's grain: the mix held at a lower rate and fewer bits (amount goes from 26 kHz and
  14 bits down to 11 kHz and 11 bits), then its filter (tone).
- **off** (the setting in a new project) leaves the mix as it is.

Each synth track's Character page has the same two, for one sound.

**Pump** (Master out's fourth knob) lowers the mix each time the kick plays, by up to 24 dB, and lets it swell
back up: the big-beat breathing of house and French touch. When a kit drives it (its kick, or a kit track), it
lowers the melodic tracks and leaves the drums alone, so the kick that drives it keeps its punch. When a melodic
track or the metronome drives it, it lowers everything. Accented kicks pump harder. The pump works even with comp
at 0, and even when the kick is muted, so a silent kick can drive it: write a kick on a track, mute it, and the
mix breathes to a beat nobody hears. At 0 (where a new project starts) it is off. Its **SEL** list has:

- **pump by**: what drives it. **kick** is any kick of a kit (black key 1, or any key with the kick model).
  **T1** to **T8** is that track: a kit's kicks (so one kit's kick drives it and another's doesn't), or any note
  of a melodic track (a bass, a chord, a muted ghost track). **metronome** is the click, on every beat while it
  sounds.
- **release**: how fast the mix swells back, from 10 ms to 1.5 s (107 ms to start with). Long releases breathe
  across the beat; short ones only nick the kick's tail.
- **accent**: when on, each hit pumps by its velocity (a soft hit about half as deep as a full one). When off,
  every hit pumps fully.
- **master level**: the output level, which is the drive into the limiter (100 is unity).

This pump works on the whole mix. A track's own pump LFO (above) still ducks just that track, for a bass that
gets out of the kick's way while the rest plays on: its source is a track (T1 to T8: a kit track ducks it on every
hit), the conductor, the throws, the metronome, or **kick**, any kit's kick as here (the factory's pumped sub, trance's
bass, uses it). A muted kick still pumps it, as it does the mix.

<img src="img/screen-mix.png" width="240" alt="Mix: a meter for each track while playing; knobs fx I, fx II, pan and level" title="The mixer"> <img src="img/screen-sends.png" width="240" alt="FX&#x27;s Sends page: the track&#x27;s sends to FX I (delay) and FX II (reverb lush), its pan and level" title="The sends"> <img src="img/screen-master.png" width="240" alt="Master EQ: low, mid and high, flat at 64" title="Master EQ"> <img src="img/screen-master-out.png" width="240" alt="Master out: bars for drums, melodic, comp and pump; knobs drums 100, melodic 100, comp 30, pump 4.0 dB" title="Master out">

### Bluetooth

LOOM-8 can play through Bluetooth headphones or a Bluetooth speaker. This build has no Bluetooth MIDI: MIDI goes over USB
only (see MIDI below). Setup shows **BT audio**: off, the device playing, or what it is doing. Press **SEL** on Setup for
the two Bluetooth rows.

- **BT AUDIO**: on or off. Turn **ALGORITHM**, or press **SEL**. On connects the device you used last.
- **AUDIO DEVICE**: the device to play through (below).

**Headphones and speakers.** Put the headphones or speaker in pairing mode, then press **SEL** on AUDIO DEVICE. The
list's first line says what to do: "looking for devices..." while LOOM-8 looks, "pick a device. SEL connects" once
it has found some, or "none found. In pairing mode?". The devices you have used before come first, marked
"remembered" (the one in use says "playing" or "connecting"), then the ones it found, marked "new". Turn **SELECT**
to one and press **SEL** to connect. A new one is paired and remembered, and LOOM-8 remembers four. While Bluetooth
audio plays, the FM-1's own speaker and headphone jack are silent. The sound reaches your ears 150 to 300 ms after
you play, so it's for listening, not for playing in time.

- **LOOK AGAIN**: looks for devices again. Looking ends the sound for a moment, because the radio can't look and
  play at once.
- **FORGET**: **ALGORITHM** picks a remembered device, and **SEL** forgets it, after asking.

LOOM-8 keeps the setting over a restart: when BT AUDIO is on, LOOM-8
connects the device you used last again. A new project, and every project you load, keeps it as it is.

In the list, **SAVE** connects the device picked, as **SEL** does, and **HOME** goes back.

**Pairing codes.** When a phone or an app asks for a code to pair with the FM-1, the header shows it on every page
("PIN 042613"), and the screen reader says it. Type it on the phone.

### MIDI

LOOM-8 speaks MIDI over USB: what comes in over USB (or the TRS jack) plays, and what it sends goes out over USB, to a
computer. This build has no Bluetooth MIDI.

**Clock.** Setup's **CLOCK** knob decides who keeps time:

- **receive** (the setting to start with): LOOM-8 follows a MIDI clock coming in, and its Start, Continue and Stop,
  and sends no clock. With no clock coming in, it plays at its own tempo; half a second after a clock stops, it
  goes back to its own tempo.
- **send**: LOOM-8 keeps time and sends its clock, with Start, Continue and Stop, over USB. It
  ignores any clock or Start and Stop coming in.
- **internal**: LOOM-8 keeps time and neither follows nor sends a clock.

A project from 0.7 or older that sent the clock opens on send, and one that didn't opens on internal.

Each track has its own channel: T1 to T8 on channels 1 to 8, FX I on 9, FX II on 10, and the master and
the scenes on 11. Notes on channels 12 to 16 play whichever instrument track is selected (if the conductor or
throws track is selected, the last instrument track you had). LOOM-8 never sends on 12 to 16. Notes on 9 and 10
do nothing.

The TRS jack is MIDI in. Everything that comes in over USB works from it too (notes, CCs, Program Change, and
MIDI clock with start and stop), except SysEx. The FM-1 has no MIDI out jack, so LOOM-8 sends MIDI only over USB.

Each track's **SEL** list on **EDIT** has MIDI OUT. With it on, the track's notes go out on its own
channel, as long as Setup's NOTES is on too. MIDI OUT is on in a new project, and a project from an older version
that had a MIDI channel number set opens with MIDI OUT on.

Notes that come in play the track (and record), but LOOM-8 doesn't send them back out, and it doesn't send the arp
or strum they start either, so a DAW that sends them back doesn't cause a loop. The keys you play on LOOM-8 and the
sequencer's notes do go out. A track's arp, strum or hold follows the last key that played it: if a note from your
DAW joins an arp you're holding on LOOM-8, the arp stays off MIDI out until you play a key on LOOM-8 again.

A CC moves the matching knob or switch, scaled to its range. On channels 12 to 16, it moves the selected
instrument track's knob or switch.

| CC | Synth track | Kit track |
| --- | --- | --- |
| 7 | level | level |
| 10 | pan | pan |
| 91 / 93 | send I / send II | every sound's send I / II, moved by the same amount |
| 9 | mute (64 and up: muted) | mute |
| 74 | cutoff | the bus's hi cut |
| 71 | resonance | the bus's low cut |
| 73 | attack | kit attack |
| 72 | release | kit length |
| 75 | decay | - |
| 5 | glide | - |
| 1 | LFO amount | - |
| 16-26 | - | mute sound 1-11 (64 and up: muted) |
| 80-90 | - | pan of sound 1-11 |
| 102-112 | - | level of sound 1-11 |

| CC | FX I / FX II | Master |
| --- | --- | --- |
| 7 | return level | level |
| 16-19 | the effect's four knobs | EQ low / mid / high |
| 20-23 | - | color type / amount / tone / mix |
| 24-27 | - | drums level / melodic level / comp / pump |
| 28 | - | pump release |
| 74 / 75 | low-pass / high-pass | - |
| 93 | feed into FX II (channel 9 only) | - |

A mute (CC 9, or 16 to 26 on a kit) works like the mute on the Mix page and is saved into the scene playing. The
mutes for a kit's sounds work on the first four kit tracks, as on Arrange. While you record (**REC** held during
playback, or kept on with **REC** and **PLAY**), a CC on a track's parameter records into that track's own
automation.

To pick scenes 1 to 32 over MIDI, send Program Change 0 to 31 on channel 11, or notes 36 to 67 (C1 up) on that
channel. This works like Arrange's white keys, and SCENES SWITCH decides when the change happens.

CC IN, in Setup's **SEL** list (**GLO**), says what a controller's knobs send. **absolute** (to start with) is for
pots and faders: a CC's value is the parameter's place. **endless** is for endless encoders sending relative values
(on a Launchkey, set its encoders to relative): each message turns the parameter by its amount, in the knob's own
steps, so nothing jumps when the FM-1's value and the encoder's disagree. Both of the usual relative codes work:
values about 64 (65 is +1, 63 is -1) and signed values (1 is +1, 127 is -1). Mutes work the same in both settings,
because a mute is a switch: 64 or more mutes, less unmutes, so a pad that sends 127 and 0 mutes and unmutes. Like
CC OUT, it is the FM-1's setting, kept across projects.

CC OUT is in Setup's **SEL** list (**GLO**) and is on to start with. With it on, turning a mapped knob or **SEL** row
by hand sends its CC on its channel, if the track's MIDI OUT is on (FX and the master always send). LOOM-8 never
sends back what comes in, and it never sends locks, automation, presets or a kit's 91 / 93 (each sound's own send
is a separate parameter, and unmapped).

SCENES OUT comes after CC OUT in Setup's **SEL** list and is off to start with. With it on, changing the
scene on LOOM-8, or by loading a project, sends that scene's Program Change on channel 11. A scene change that
came in over MIDI isn't sent back.

## Saving

At power-on, LOOM-8 opens the project you saved or loaded last. It saves by itself three seconds after your last
change, once it is stopped and silent, because writing to the flash would cut the sound. Until then the header
says "unsaved" and **SAVE** lights. Press **SAVE** to save at once.

To save to another slot, hold **SAVE** and press white key 1 to 3, or use SAVE TO on **HOME**'s **SEL** list and
turn **ALGORITHM** to the slot. LOOM-8 asks first if the slot holds another project. NEW PROJECT starts in the
first empty slot. If all three are taken, it has no slot and waits for SAVE TO before it saves. NEW PROJECT does not
save the project you leave: with changes not saved yet (nothing is saved while playing) it asks LOSE UNSAVED CHANGES?,
as LOAD PROJECT does. Press **HOME** there and **SAVE** first to keep them. To save only when
you press **SAVE**, set AUTOSAVE to off in Setup's **SEL** list (**GLO**). Every project keeps that
choice.

A scene, a pattern or a bar loop still waiting for its bar line when you stop is dropped by NEW PROJECT, LOAD PROJECT
and by picking another scene while stopped: **PLAY** then starts the scene you see. Without any of those, **PLAY** starts
the scene that was waiting. A pattern picked while stopped likewise replaces one that was waiting on its track, and
undoing a new scene before its bar line drops its cue. A bake still waiting or recording, a throw or a solo you
latched, and what COPY SOUND, COPY DRUM and COPY SCENE took also end with the project they were made in. The first time a blank project enters the song or the fugue, it goes to scene 1, the one the
machine makes.

A new project starts with a band picked at random from the factory presets: the kit on T1, then on T2 to T8 a bass
(mono), a polyphonic synth, a pad, a mono lead, keys, an effect and a pluck or bell, with every track following
the conductor. RANDOMIZE PRESETS on **HOME**'s **SEL** list picks another band for T2 to T8 (it asks first) and
keeps the patterns, the kit and the mix. A project saves every knob as you left it, not the preset it came from.

**Projects have no names.** A project is its slot: LOAD PROJECT and SAVE TO show Proj 1, Proj 2 and Proj 3, and
mark which are empty and which is open.

**Older projects.** Projects saved by 0.5-beta to 0.5.4-beta load and are converted: their scenes go into the
thirty-two, MIDI notes are switched on, and T1 to T8 go on channels 1 to 8. Projects saved by this version don't
open in older ones, and opening an older project here marks it as this version's, so it no longer opens in the older
version either.

**Going back to an older version: back up first.** An older version (Deep Hauser RC1 among them) does not see a
project from this version at all: it shows that slot as empty. NEW PROJECT there can take the slot, and the autosave
then writes the new project over yours about 3 seconds later, without asking; SAVE TO that slot replaces it without
asking either. Back up your projects (below) before you put an older version on the FM-1. This version does not do
that to a project from a newer one: it shows the slot as taken (LOAD says OLD FORMAT and leaves it as it is) and asks
before SAVE TO replaces it.

**Backup.** To keep the three projects, the user presets and kits, and the sample bank on a computer, and put them back
later, use this firmware's own backup tools, with the FM-1 connected by USB. From a terminal, in the firmware's folder:

- projects and presets: `python3 base/tools/fm1_backup.py backup FILE --magic LM8B` and `restore FILE`
- samples: `python3 tools/loom_samples.py backup FILE` and `restore FILE`

Don't use the backup page on the LOOM-8 website (charlesvestal.github.io): it is made for the original LOOM-8
firmware, which keeps its sounds differently from this one.

A backup holds the projects as they were last saved, so save anything you want in it first. Putting a backup back
replaces all three projects and the presets. LOOM-8 only takes a backup while it is stopped. It first receives the
whole backup and puts a copy of it aside in its memory. Only then does it ask, on its screen (**SEL** yes, **HOME** no).
If you press **HOME**, or nobody answers within a minute, your projects and presets stay as they are. Once you say yes,
it writes the backup from the copy it put aside, so pulling the cable at that point does no harm. If the power goes off
while it writes, it finishes the restore the next time you switch it on.

LOOM-8 also keeps each project's copy from before its last save: if a save is cut short by a power loss, it loads the
project from that copy. A restore puts its copy aside in free memory first; only when the FM-1 is nearly full does it
use some of those older copies too, and then they are gone even if you press HOME. So if a save was ever cut short,
save that project again before you restore.

**When there is no room.** The three projects share 20 blocks of memory (3.75 KB each). A new or small project uses
2 blocks, a big one up to 7. The copy LOOM-8 puts aside goes into the blocks the projects on the FM-1 are not using,
so a restore needs the backup's blocks and the FM-1's to add up to 20 or less. For example, three small projects in a
backup always fit next to three small ones on the FM-1, but three big ones (5 blocks each) only fit next to projects
that use 5 blocks or less in all. LOOM-8 counts this before it writes anything. If there is not enough room, it does
not restore: it shows NO ROOM TO RESTORE, NOTHING CHANGED, and nothing on it has changed at all. The tool says how many
blocks the backup needs, how many are free, and how many more it would take.

Check those numbers before you save over a project to make room. A saved project always keeps at least 2 blocks (a new
project), so with all three slots saved, at most 14 blocks can be free. A backup that needs more than 14 cannot go back
onto that FM-1, and saving new projects over yours will not change that: it fits only on an FM-1 where a slot has
never been saved to and the others are small. Replacing a project with a new one frees that project's blocks less 2.

On a sound page, hold **SAVE** and press white key 1 to 16 to keep the track's sound as that user preset.

## Page by page

| Button | Page | KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 | Keys |
| --- | --- | --- | --- | --- | --- | --- |
| HOME | Mode | mode (compose) | key | scale | tempo | the keys play; ALGORITHM: the track |
| HOME, SELECT (song machine) | Machine | the track's sound | its player | its speed | its entropy | black: scenes 1-11 (at the bar), white: play ALGORITHM's track (1-4); SEL: reroll the track or the scene, bake the track |
| HOME, SELECT (or SEQ, SELECT twice) | Arrange | tempo | groove | amount | the track's pattern | white: scenes (OCT: 17 to 32), black: mutes (hold a kit's: white 1-11 are its sounds); SEL: load, save to, new project, randomize presets, the song, when scenes switch |
| HOME, SELECT twice (or SEQ, SELECT three times) | Song | slot | scene | bars | at end | white: add a scene (OCT: 17 to 32) |
| SEQ | Steps | pattern | length | scale | groove | white: steps, black: sound (drums); SEQ held: a keyboard |
| SEQ, a step held | Steps | velocity | length | chance | pitch | white: length or more steps, black: sounds; PRESETS: the step's sound shown (drums: velocity, chance and tricks are its) |
| SEQ, a step held + ARP | Steps | trick 1 | its value | trick 2 | its value | PRESETS: the step's sound shown (drums) |
| SEQ, SELECT | Bar | quant | note | groove | shape | black: scale; SEQ held, black 1-4: jump or loop bars |
| EDIT | Engine | the engine's four | | | | play |
| EDIT, SELECT (knit) | Sub | osc 2 | level | sub | noise | play |
| EDIT, SELECT (rayon) | Sub | fall | floor | keyscale | | play |
| EDIT, SELECT (sample, loop modes) | Loop | loop start | loop len | | | play |
| EDIT, SELECT (next to last) | Octave Range | octave | | | | play |
| EDIT, SELECT (last) | Poly Config | mode | porta | bend | volume | play |
| EDIT, drum track | Engine, Key, Sends | the key's knobs; model, random, pan, volume; its fx I, fx II | | | | black: the key |
| ENV | Envelope | attack | decay | sustain | release | play |
| ENV, SELECT | Filter | cutoff | reso | env | keytrack | play; PRESETS: the type |
| ENV, SELECT twice | Filter env | attack | decay | sustain | release | play |
| ENV, drum track | Envelope | the key's attack | hold | decay | lag | black: the key |
| ENV, drum track, SELECT | Filter | the key's cutoff | reso | env | drive | black: the key; PRESETS: the type |
| ENV, drum track, SELECT twice | Kit env | lag | attack | random | length | play |
| ENV, drum track, SELECT 3 times | Kit filter | low cut | comp | drive | hi cut | play; PRESETS: on or off |
| FX | Character | type | amount | tone | mix | play; PRESETS: the type |
| FX, SELECT | Sends | fx I | fx II | pan | level | play |
| FX, SELECT twice | FX I, FX II | the effect's four | | | | play; PRESETS: the effect (and the reverb's mode) |
| FX, SELECT four times | Throws | latch | | | | low: drum throws, high: melodic throws |
| LFO | LFO | type | the type's three | | | play |
| LFO, SELECT | LFO 2 | the type's fourth and fifth | | | | play |
| ARP | Players | player | its first | its second | its third | play, through the player (random: Players 2 its randomization, Players 3 the octaves down and up) |
| ARP, SELECT | Players 2, Hold | the arp's length, style, glide, stereo; hold | | | | play |
| ARP (Euclid) | Euclid | player | pulse | steps | rotate | PRESETS: the generator; SEL: bake to steps (Euclid off) |
| ARP, SELECT (Euclid) | Euclid 2, Euclid GEN | note, velocity, on, logic; generator, layer | | | | a kit: sound, velocity, logic, on |
| ARP (Stars) | Stars | player | catalog | spin | tilt | PRESETS: the catalog; SEL: reset |
| ARP, SELECT (Stars) | Stars 2, Stars 3 | density, spread, velocity, entropy; gate, polyphony, octave, probability | | | | a kit: map; sounds |
| GLO | Mix | FX I | FX II | pan | level | black: tap to mute, hold to solo (several together) |
| GLO, SELECT | Master EQ | low | mid | high | | |
| GLO, SELECT | Master color | color | amount | tone | mix | |
| GLO, SELECT | Master out | drums | melodic | comp | pump | SEL: pump by, release, accent, level |
| GLO, SELECT | LFO | shape | rate | amount | dest | black: the tracks it moves; white 1-11: a kit's sound, 12 all |
| GLO, SELECT | Setup | lights | clock | notes | theme | SEL: Bluetooth audio and its device, USB audio, loop throws, autosave, CC out, scenes out |

The aux tracks' **EDIT** pages:

- COND has key, scale and link. Page 2 is the routing (black keys toggle a track), and page 3 is Follow
  (**KNOB 1**, or a black key, picks the track the chords come from).
- THROW has latch.
- FX I and FX II have the effect's four knobs, and on page 2 hp, lp and the send to FX II.

## Screen reader

Connect the FM-1 by USB and open https://charlesvestal.github.io/fm1-reader/ in Chrome or Edge. LOOM-8 says
each page, knob value, step, scene and message as it changes, and the whole screen when you ask. The words
it uses are published with this site, so every version reads its own screen correctly.

## Credits

This is an unofficial fork of LOOM-8 by Charles Vestal (https://github.com/charlesvestal/fm1-loom); `CREDITS.md` names
everyone. The random player and the harmony follow modes are Jan Forst's. The Stars constellations: the figures are from
Stellarium's "modern" sky culture, by Stellarium's team, the positions from the HYG database v4.1 by astronexus, both CC
BY-SA 4.0 (https://creativecommons.org/licenses/by-sa/4.0/), changed. Fiber Art's recordings are CC0, from freesound.org:
LiezelDippenaar, katfolker, ValentinPetiteau, randbsoundbites, el_boss, Soundscape_Leuphana, HanulSkyGirl and juliadang.

LOOM-8's way of working owes a great deal to teenage engineering's OP-XY; LOOM-8 is not affiliated with
teenage engineering. Built on fm1-base and felucca-bsp, from Felucca by Leo Kuroshita (Hügelton Instruments),
with Polly's menus and X0X's sequencer discipline. Cane and voile are Mutable Instruments Braids by Émilie Gillet
(MIT); acid is X0X's 303, from Open303 by Robin Schmidt (MIT), with jc303's Devilfish ranges by midilab and dm-Rat's
RAT drive by Dave Mollen (GPL-3.0), which makes LOOM-8 GPL-3.0 as a whole; the plate reverb is after 9W9 by athousanddetails, and its PlayStation modes are
PSXVerb's. The factory breaks are free loops by u/FCTRYBEATS, the 909
kick, snare and clap are renders of 9W9 by athousanddetails (the hat is ER-99's, by Matthew Cieplak), and the recorded instruments come from the Versilian Studios Chamber Orchestra 2
Community Edition (CC0). PhotoSynthesis' crank (BeatNick) is cut from "Ansco Co. Binghamton N.Y. Vintage Camera -
produced in 1903" by alexdarek (https://freesound.org/s/721024/), CC BY 4.0
(https://creativecommons.org/licenses/by/4.0/), resampled and re-encoded for LOOM-8. Bluetooth runs on Optimist's own stack by Henri David (MPL-2.0), with Android's SBC encoder
(Apache-2.0), micro-ecc by Kenneth MacKay (BSD-2-Clause) and the radio's set-up after JieLi's AC79 SDK (Apache-2.0).
