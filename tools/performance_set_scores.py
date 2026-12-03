"""Four-bar, 4/4 scores for the Mashine playtest. The live part is always open.
Pitched cells are semitone offsets from the tonic. Two-note voicings leave
space for MPE polyphony. Rhythm positions below are counted from 1.
"""
GROOVES = {
    # kick, snare, closed hat, open hat, last-bar ghost snare
    "dub":   ("1 11", "9s", "3g 5s 7g 11s 15g", "", "15g"),
    "low":   ("1 7s 12", "9", "3s 5g 7s 11s 13g 15s", "", "16g"),
    "house": ("1 5 9 13", "5s 13", "3s 7s 11s", "15s", "16g"),
    "push":  ("1 5 9 13", "5 13", "2g 4g 6g 8g 10g 12g 14g 16g", "3s 7s 11s 15s", "12g"),
    "break": ("1 7 11", "5 13 16g", "1g 3s 4g 7s 9g 11s 12g", "15s", "10g"),
    "roll":  ("1 10 11s", "5 8g 13", "1g 3s 6g 7s 9g 11s 14g 15s", "", "16g"),
    "hop":   ("1 4s 11", "5s 13", "1g 3s 5g 7s 9g 11s 13g 15s", "", "12g"),
    "tape":  ("1 7s 10", "5 13s", "3s 7g 11s 14g 15s", "", "8g"),
    "hush":  ("1s", "", "", "", ""),
    "slow":  ("1 12s", "9g", "7g 15g", "", "")
}
BASS = {
    # start, length, semitones above chord root
    "weight": [(1,7,0),(11,5,0)],
    "dub":    [(1,4,0),(7,2,7),(11,4,0)],
    "off":    [(3,2,0),(7,2,0),(11,2,0),(15,2,0)],
    "lift":   [(3,2,0),(7,2,0),(11,2,12),(15,2,0)],
    "break":  [(1,5,0),(7,2,0),(11,4,7),(15,2,0)],
    "roll":   [(1,5,0),(7,3,7),(11,5,0)],
    "late":   [(1,6,0),(10,3,0),(15,2,7)],
    "hold":   [(1,15,0)],
}
CHORDS = {"skank":[(7,1),(15,1)],"float":[(1,14)],"cut":[(4,2),(11,3)],
          "stab":[(3,2),(11,2)],"air":[(3,11)],"wash":[(1,16)]}
# root displacement and close-voiced guide tones
VOICING = {"i":(0,15,19),"m7":(0,15,22),"open":(0,19,26),
           "VI":(-4,12,15),"VII":(-2,14,17),"iv":(5,12,20),
           "IV":(5,12,21),"III":(3,10,19)}
NOTES = "C C# D D# E F F# G G# A A# B".split()

# title, key, tempo, feel, rhythm, swing, harmony, bass figure, chord rhythm,
# bass / chord / lead presets. DRUMS is Circuit 8 in every set.
ARRANGEMENTS = [
 ("Undertow","D minor",76,"Deep dub","dub",5,"i i m7 VII","weight","skank","SUB FLOOR","DUB STAB","HANG DING"),
 ("Basement Air","F minor",84,"Half-time","low",3,"i i VI VI","late","air","OCTAVE BASS","WET TAPE","THROAT"),
 ("After Pressure","E Dorian",80,"Dub","low",6,"i m7 IV IV","dub","skank","SUB FLOOR","WORN EP","HOLLOW PIPE"),
 ("Slab","C minor",68,"Dirge","slow",0,"i i VI i","hold","float","GROWL BASS","LOW FOG","BOWED IRON"),
 ("First Light","E minor",124,"Uplift","house",0,"i VI III VII","off","air","PULSE BASS","WET TAPE","CINDER"),
 ("Lift Shaft","D Dorian",127,"Pumping house","push",0,"m7 i IV VII","lift","stab","OCTAVE BASS","DUB STAB","DARK BRASS"),
 ("Slipstream","F minor",120,"Deep house","house",4,"i m7 VI VII","off","cut","SUB FLOOR","WORN EP","GLASS BOW"),
 ("Headroom","G minor",128,"Driving house","push",0,"i i VI VII","off","float","PULSE BASS","LOW FOG","RIBBON LEAD"),
 ("Cut Through","E minor",134,"Breakbeat","break",2,"i i VII VII","break","cut","PULSE BASS","ROSE KEYS","CINDER"),
 ("Gravel","D minor",110,"Broken beat","roll",5,"m7 i iv VII","roll","stab","GROWL BASS","DUB STAB","HANG DING"),
 ("Night Bus","F minor",164,"Rolling breaks","roll",0,"i VI i VII","weight","float","SUB FLOOR","WET TAPE","FLUTE AIR"),
 ("Needle Drop","D Dorian",88,"Chill-hop","hop",9,"m7 m7 IV IV","late","air","SUB FLOOR","WORN EP","FELT TINE"),
 ("Soft Focus","E minor",82,"Chill-hop","tape",8,"i VI iv VII","dub","float","OCTAVE BASS","ROSE KEYS","PAN HALO"),
 ("Long Shadow","C minor",62,"Dark ambient","hush",0,"i open VI VI","hold","wash","SUB FLOOR","STEEL VEIL","HOLLOW PIPE"),
 ("Warm Stone","D minor",70,"Ambient handpan","slow",0,"open i VI VII","hold","float","SUB FLOOR","LOW FOG","HANG DING"),
 ("Below Sea","F Dorian",66,"Drone","hush",0,"i open IV open","hold","wash","SUB FLOOR","GLASS BOW","WET TAPE"),
]

# Bass, chords, lead, drums. Tuned against four-bar native stem renders.
FADERS = [
    (88,100,108,49),(94,76,89,46),(89,101,87,45),(86,71,95,34),
    (103,78,94,36),(100,94,92,37),(94,93,90,37),(102,72,88,36),
    (99,86,94,38),(92,94,108,44),(89,74,91,40),(89,85,111,44),
    (94,83,111,44),(81,76,86,32),(80,72,106,32),(81,69,92,31)
]

def note(n):
    return NOTES[n % 12] + str(n // 12 - 1)

def score(slot, layout):
    title,key,bpm,style,beat,swing,changes,bfig,cfig,bass,chords,lead = layout
    tonic = 36 + NOTES.index(key.split()[0])
    bass_line, chord_line = [], []
    drums = {lane:[] for lane in ("kick","snare","hat","open")}
    kick,snare,hat,opened,fill = GROOVES[beat]
    for bar,chord in enumerate(changes.split()):
        offset = bar * 16
        root,a,b = VOICING[chord]
        for j,(step,duration,interval) in enumerate(BASS[bfig]):
            pitch = tonic + root + interval
            if bfig == "off" and bar == 3 and step == 15:
                pitch += 12
            velocity = (100,84,92,81)[j]
            bass_line.append(f"{offset+step}:{duration}:{velocity}:{note(pitch)}")
        for j,(step,duration) in enumerate(CHORDS[cfig]):
            velocity = 63 if j else 74
            chord_line.append(f"{offset+step}:{duration}:{velocity}:{note(tonic+a)},{note(tonic+b)}")
        rhythm = [kick, snare + (" "+fill if bar==3 else ""), hat, opened]
        if beat=="hush" and bar%2:
            rhythm[0]=""
        for lane,items in zip(drums,rhythm):
            for token in items.split():
                digit=token.rstrip("!sg")
                drums[lane].append(str(offset+int(digit))+token[len(digit):])
    return dict(slot=slot,name=title,key=key,bpm=bpm,style=style,play="Play "+lead+" on track 4.",
                sounds=[bass,chords,lead],length=64,swing=swing,kit=[61,48,48,5],
                levels=FADERS[slot-1],
                global_fx={"G_DUCK":40 if beat in ("house","push") else 0},
                gates=[94 if bfig=="hold" else 83,88],
                drums={k:" ".join(v) for k,v in drums.items()},bass=" ".join(bass_line),
                chords=" ".join(chord_line))

SCORES = [score(i, layout) for i,layout in enumerate(ARRANGEMENTS,1)]
