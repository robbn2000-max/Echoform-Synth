"""Where each sound lives in the browser.

A sound is filed in five orders at once: sound type (its `cat`, e.g. Kick), genre, sound world,
classic category and bank. World and classic category are set here for every kind of sound, so
that no preset can be missing in one of them (checked by make_library.py and Tests/LibraryCheck.inc).
The lists must match ef::PresetLibrary::worlds() / classics().
"""
WORLDS = ['Spannungswerk', 'Glasfaser', 'Bandsalat', 'Studio A', 'Kellerlabor', 'Starkstrom', 'Strobo', 'Schwerelos', 'Biotop', 'Glut',
          'Neonleinwand', 'Kammerspiel', 'Petrischale', 'Instrumentarium', 'Rampenlicht', 'Stimmlabor', 'Schaltkreis', 'Rohmaterie']
CLASSICS = ['Arp + BPM', 'Bells + Vibes', 'Bowed Colors', 'Distortion', 'Electro Perc', 'Electronic Chaos', 'Ethnic World', 'Guitars', 'Hits + Stabs', 'Human Voices',
            'Keyboards', 'Noisescapes', 'Organs', 'Pads + Strings', 'Percussive Organic', 'Retro', 'String Machines', 'Synth Bass', 'Synth Long', 'Synth Mono',
            'Synth Poly', 'Synth Short', 'Textures Playable', 'Textures Soundscapes', 'Transition Effects', 'Tape Keys']

# the world a genre leans to, for sounds that are defined by their genre (drums, basses, risers)
SCENE = {'Hip-Hop': 'Studio A', 'Trap': 'Studio A', 'Drill': 'Studio A', 'R&B': 'Studio A', 'Pop': 'Studio A', 'EDM': 'Studio A', 'Future Bass': 'Studio A', 'Afro & Dancehall': 'Studio A',
         'Boom Bap': 'Bandsalat', 'Lo-Fi': 'Bandsalat', 'House': 'Strobo', 'Techno': 'Strobo', 'Trance': 'Strobo', 'UK Garage': 'Strobo',
         'Hardstyle': 'Starkstrom', 'Dubstep': 'Starkstrom', 'Drum and Bass': 'Starkstrom', 'Synthwave': 'Spannungswerk', 'Ambient': 'Schwerelos', 'Cinematic': 'Neonleinwand', 'Metal': 'Starkstrom'}
S = '*'   # placeholder: world of the first genre

T = {  # noun: (worlds, classic categories)
 # drums
 'Kick': (S, 'Electro Perc'), 'Hardkick': ('Starkstrom', 'Electro Perc|Distortion'), 'Tieftöner': ('Neonleinwand|Rohmaterie', 'Electro Perc|Hits + Stabs'), 'Analogkick': ('Spannungswerk', 'Electro Perc|Retro'),
 'Snare': (S, 'Electro Perc'), 'Rimshot': (S, 'Electro Perc|Percussive Organic'), 'Besen': ('Bandsalat|Biotop', 'Percussive Organic'), 'Clap': (S, 'Electro Perc'), 'Snap': ('Studio A|Biotop', 'Percussive Organic|Electro Perc'),
 'Publikum': ('Rohmaterie|Neonleinwand', 'Percussive Organic|Hits + Stabs'), 'Hat': (S, 'Electro Perc'), 'Open Hat': (S, 'Electro Perc'), 'Pedal Hat': (S, 'Electro Perc'), 'Chiphat': ('Schaltkreis|Spannungswerk', 'Electro Perc|Retro'),
 'Crash': ('Studio A', 'Electro Perc|Transition Effects'), 'Ride': (S, 'Electro Perc'), 'Splash': ('Studio A', 'Electro Perc'), 'China': ('Starkstrom', 'Electro Perc'), 'Gong': ('Rohmaterie|Kammerspiel', 'Percussive Organic|Ethnic World'),
 'Tom': ('Studio A|Spannungswerk', 'Electro Perc'), 'Conga': ('Biotop|Instrumentarium', 'Percussive Organic|Ethnic World'), 'Logdrum': ('Studio A|Strobo', 'Percussive Organic|Synth Bass'), 'Woodblock': ('Biotop', 'Percussive Organic'),
 'Cowbell': ('Spannungswerk|Studio A', 'Electro Perc|Retro'), 'Shaker': ('Biotop', 'Percussive Organic'), 'Metallschlag': ('Kellerlabor|Rohmaterie', 'Electro Perc|Hits + Stabs'), 'Claves': ('Biotop|Instrumentarium', 'Percussive Organic|Ethnic World'),
 'Glitch': ('Kellerlabor|Schaltkreis', 'Electronic Chaos|Electro Perc'), 'Zap': ('Schaltkreis|Spannungswerk', 'Electro Perc|Hits + Stabs'), 'Triangel': ('Biotop|Instrumentarium', 'Percussive Organic'), 'Tabla': ('Biotop|Instrumentarium', 'Ethnic World|Percussive Organic'),
 # bass
 '808': (S, 'Synth Bass'), 'Subbass': ('Glut|Studio A', 'Synth Bass'), 'Leiterbass': ('Spannungswerk|Glut', 'Synth Bass|Synth Mono'), 'Acid': ('Spannungswerk|Strobo', 'Synth Bass|Synth Mono'), 'Pluckbass': ('Strobo|Studio A', 'Synth Bass|Synth Short'),
 'FM-Bass': ('Glasfaser|Strobo', 'Synth Bass'), 'Growl': ('Starkstrom|Kellerlabor', 'Synth Bass|Distortion'), 'Wobble': ('Starkstrom', 'Synth Bass|Arp + BPM'), 'Neurobass': ('Starkstrom|Kellerlabor', 'Synth Bass|Distortion'), 'Donk': ('Strobo', 'Synth Bass|Synth Short'),
 'Orgelbass': ('Strobo|Glasfaser', 'Synth Bass|Organs'), 'Retrobass': ('Spannungswerk', 'Synth Bass|Retro'), 'Zupfbass': ('Glut|Biotop', 'Synth Bass|Guitars'), 'Reese': (S, 'Synth Bass|Synth Mono'), 'Hoover': ('Starkstrom|Strobo', 'Synth Mono|Retro'),
 # leads
 'Supersaw': ('Strobo|Studio A', 'Synth Poly'), 'Monolead': ('Spannungswerk|Rampenlicht', 'Synth Mono'), 'Sync-Lead': ('Spannungswerk', 'Synth Mono'), 'Chiplead': ('Bandsalat|Glasfaser', 'Synth Mono|Retro'), 'Hardlead': ('Starkstrom', 'Distortion|Synth Mono'),
 'FM-Lead': ('Glasfaser|Studio A', 'Synth Mono'), 'Flötenlead': ('Studio A|Biotop', 'Synth Mono|Ethnic World'), 'Vocal-Lead': ('Studio A|Stimmlabor', 'Synth Mono|Human Voices'), 'Trancelead': ('Strobo', 'Synth Poly|Synth Short'),
 'Bambusflöte': ('Instrumentarium|Biotop', 'Ethnic World'), 'Rohrblatt': ('Instrumentarium|Kammerspiel', 'Ethnic World'), 'Bandflöte': ('Bandsalat', 'Tape Keys|Retro'), 'Fuzzlead': ('Starkstrom|Kellerlabor', 'Distortion|Synth Mono'), 'Rückkopplung': ('Petrischale|Starkstrom', 'Distortion|Bowed Colors'),
 # plucks, guitars
 'Pluck': (S, 'Synth Short|Synth Poly'), 'Marimba': ('Biotop|Instrumentarium', 'Percussive Organic|Bells + Vibes'), 'Kalimba': ('Biotop|Instrumentarium', 'Ethnic World|Percussive Organic'), 'Glaspluck': ('Glasfaser|Schwerelos', 'Synth Short|Bells + Vibes'),
 'Wavepluck': ('Kellerlabor|Glasfaser', 'Synth Short'), 'Kurzsequenz': ('Strobo|Spannungswerk', 'Synth Short'), 'Saite': ('Biotop|Glut', 'Guitars'), 'Nylongitarre': ('Instrumentarium|Glut', 'Guitars'), 'Stahlsaite': ('Instrumentarium|Kammerspiel', 'Guitars'),
 'Dämpfgitarre': ('Instrumentarium|Studio A', 'Guitars|Synth Short'), 'Chorusgitarre': ('Instrumentarium|Spannungswerk', 'Guitars'), 'Zerrgitarre': ('Starkstrom|Instrumentarium', 'Guitars|Distortion'), 'Flageolett': ('Petrischale|Schwerelos', 'Guitars|Bells + Vibes'),
 'Harfe': ('Instrumentarium|Kammerspiel', 'Guitars|Percussive Organic'), 'Bordunlaute': ('Instrumentarium|Biotop', 'Ethnic World|Guitars'), 'Wölbzither': ('Instrumentarium|Biotop', 'Ethnic World|Guitars'), 'Hackbrett': ('Instrumentarium|Kammerspiel', 'Ethnic World|Percussive Organic'),
 'Metalgitarre': ('Starkstrom|Instrumentarium', 'Guitars|Distortion'), 'Riffgitarre': ('Starkstrom|Instrumentarium', 'Guitars|Distortion'), 'Palm Mute': ('Starkstrom|Instrumentarium', 'Guitars|Distortion'),
 'Djentgitarre': ('Starkstrom|Neonleinwand', 'Guitars|Distortion'), 'Thrashgitarre': ('Starkstrom|Instrumentarium', 'Guitars|Distortion'), 'Doomgitarre': ('Starkstrom|Kellerlabor', 'Guitars|Distortion'),
 'Metal-Lead': ('Starkstrom|Rampenlicht', 'Guitars|Distortion'), 'Zwillingslead': ('Starkstrom|Rampenlicht', 'Guitars|Distortion'), 'Obertonschrei': ('Starkstrom|Petrischale', 'Guitars|Distortion'), 'Düsterclean': ('Instrumentarium|Neonleinwand', 'Guitars'),
 'Metalbass': ('Starkstrom|Instrumentarium', 'Guitars|Distortion'), 'Djentbass': ('Starkstrom|Neonleinwand', 'Guitars|Distortion'), 'Fuzzbass': ('Starkstrom|Kellerlabor', 'Guitars|Distortion'), 'Fingerbass': ('Instrumentarium|Glut', 'Guitars'), 'Dämpfbass': ('Starkstrom|Instrumentarium', 'Guitars|Distortion'),
 # keys, organs, bells
 'E-Piano': ('Rampenlicht|Glut', 'Keyboards'), 'Tine': ('Glasfaser|Rampenlicht', 'Keyboards|Bells + Vibes'), 'Clavinet': ('Rampenlicht|Bandsalat', 'Keyboards'), 'Staubpiano': ('Bandsalat|Glut', 'Keyboards|Retro'), 'Housepiano': ('Strobo|Rampenlicht', 'Keyboards'),
 'Cembalo': ('Instrumentarium|Kammerspiel', 'Keyboards'), 'Akkordeon': ('Instrumentarium|Rampenlicht', 'Keyboards|Ethnic World'), 'Flügel': ('Rampenlicht|Instrumentarium', 'Keyboards'), 'Celesta': ('Kammerspiel|Instrumentarium', 'Keyboards|Bells + Vibes'),
 'Polysynth': ('Rampenlicht|Spannungswerk', 'Synth Poly'), 'Digitaltaste': ('Glasfaser|Rampenlicht', 'Keyboards|Synth Poly'),
 'Orgel': ('Rampenlicht|Instrumentarium', 'Organs'), 'Kirchenorgel': ('Kammerspiel|Instrumentarium', 'Organs'), 'Rockorgel': ('Rampenlicht', 'Organs|Distortion'), 'Heimorgel': ('Bandsalat', 'Organs|Retro'), 'Harmonium': ('Kammerspiel|Biotop', 'Organs|Ethnic World'), 'Lichttonorgel': ('Bandsalat', 'Tape Keys|Organs'),
 'Glocke': ('Studio A|Glasfaser', 'Bells + Vibes'), 'Glockenspiel': ('Instrumentarium|Kammerspiel', 'Bells + Vibes'), 'Kristall': ('Schwerelos|Glasfaser', 'Bells + Vibes'), 'Kirchenglocke': ('Kammerspiel|Rohmaterie', 'Bells + Vibes'), 'Spieluhr': ('Bandsalat|Kammerspiel', 'Bells + Vibes|Retro'),
 'Vibraphon': ('Instrumentarium|Glut', 'Bells + Vibes'), 'Steeldrum': ('Instrumentarium|Biotop', 'Ethnic World|Bells + Vibes'), 'Handpan': ('Biotop|Instrumentarium', 'Ethnic World|Percussive Organic'), 'Gamelan': ('Petrischale|Instrumentarium', 'Ethnic World|Bells + Vibes'),
 # pads, strings, voices
 'Warmpad': ('Glut|Rampenlicht', 'Pads + Strings'), 'Trancepad': ('Strobo', 'Pads + Strings|Synth Poly'), 'Glaspad': ('Glasfaser|Schwerelos', 'Pads + Strings|Synth Long'), 'Wanderpad': ('Schwerelos|Kellerlabor', 'Synth Long|Textures Playable'), 'Dunkelpad': ('Glut|Neonleinwand', 'Pads + Strings'),
 'Retropad': ('Spannungswerk|Rampenlicht', 'Pads + Strings|Retro'), 'Schwebepad': ('Schwerelos|Bandsalat', 'Pads + Strings|Synth Long'), 'Morphfläche': ('Spannungswerk|Schwerelos', 'Synth Long'), 'Zerrwand': ('Starkstrom|Neonleinwand', 'Distortion|Synth Long'),
 'Streicher': ('Kammerspiel|Instrumentarium', 'Pads + Strings|Bowed Colors'), 'Staccato': ('Kammerspiel|Studio A', 'Bowed Colors|Synth Short'), 'Solovioline': ('Kammerspiel|Instrumentarium', 'Bowed Colors'), 'Cello': ('Kammerspiel|Instrumentarium', 'Bowed Colors'),
 'Streichglas': ('Petrischale|Schwerelos', 'Bowed Colors|Textures Playable'), 'Streichmetall': ('Petrischale|Rohmaterie', 'Bowed Colors|Textures Soundscapes'), 'Stringmaschine': ('Spannungswerk|Rampenlicht', 'String Machines|Pads + Strings'), 'Phasenstreicher': ('Spannungswerk', 'String Machines|Synth Long'),
 'Pizzicato': ('Kammerspiel|Biotop', 'Percussive Organic|Bowed Colors'), 'Bandstreicher': ('Bandsalat', 'Tape Keys|String Machines'),
 'Chor': ('Stimmlabor|Kammerspiel', 'Human Voices'), 'Geisterstimme': ('Stimmlabor|Petrischale', 'Human Voices|Textures Playable'), 'Frauenchor': ('Stimmlabor|Kammerspiel', 'Human Voices'), 'Männerchor': ('Stimmlabor|Kammerspiel', 'Human Voices'), 'Vokalstab': ('Stimmlabor|Strobo', 'Human Voices|Hits + Stabs'),
 'Kehlgesang': ('Stimmlabor|Petrischale', 'Human Voices|Ethnic World'), 'Summen': ('Stimmlabor|Glut', 'Human Voices'), 'Bandchor': ('Bandsalat|Stimmlabor', 'Tape Keys|Human Voices'),
 # brass, stabs, rhythm
 'Synthbrass': ('Spannungswerk|Rampenlicht', 'Synth Poly|Retro'), 'Brass-Stab': ('Studio A', 'Hits + Stabs|Synth Short'), 'Ravestab': ('Strobo|Starkstrom', 'Hits + Stabs|Retro'), 'Dubstab': ('Strobo|Kellerlabor', 'Hits + Stabs|Synth Short'), 'Quintstab': ('Strobo|Studio A', 'Hits + Stabs|Synth Poly'),
 'Orchesterhit': ('Bandsalat|Glasfaser', 'Hits + Stabs|Retro'), 'Trompete': ('Instrumentarium|Kammerspiel', 'Synth Mono'), 'Hornsatz': ('Kammerspiel|Neonleinwand', 'Pads + Strings|Textures Playable'),
 'Gater': ('Strobo', 'Arp + BPM'), 'Pumpflächen': ('Strobo|Studio A', 'Arp + BPM|Pads + Strings'), 'Filterpuls': ('Strobo|Spannungswerk', 'Arp + BPM'), 'Zufallsfilter': ('Kellerlabor|Schaltkreis', 'Arp + BPM|Electronic Chaos'), 'Tremolotaste': ('Studio A|Glut', 'Arp + BPM|Keyboards'),
 'Triolenpuls': ('Neonleinwand|Strobo', 'Arp + BPM'), 'Glaspuls': ('Glasfaser|Schwerelos', 'Arp + BPM|Bells + Vibes'), 'Punktierung': ('Strobo|Spannungswerk', 'Arp + BPM|Synth Poly'),
 # effects
 'Laser': ('Schaltkreis', 'Electronic Chaos|Hits + Stabs'), 'Sirene': ('Schaltkreis|Strobo', 'Electronic Chaos'), 'Subdrop': ('Schaltkreis|Starkstrom', 'Transition Effects'), 'Zufallsbot': ('Schaltkreis|Kellerlabor', 'Electronic Chaos'), 'Glitchwelle': ('Kellerlabor|Schaltkreis', 'Electronic Chaos'),
 'Münze': ('Schaltkreis|Bandsalat', 'Hits + Stabs|Retro'), 'Bandstopp': ('Bandsalat|Schaltkreis', 'Transition Effects|Retro'), 'Funkspruch': ('Schaltkreis|Kellerlabor', 'Noisescapes|Electronic Chaos'), 'Zauber': ('Schaltkreis|Schwerelos', 'Transition Effects|Bells + Vibes'),
 'Schaltfehler': ('Schaltkreis|Kellerlabor', 'Electronic Chaos'), 'Stinger': ('Neonleinwand|Schaltkreis', 'Hits + Stabs'),
 'Rauschriser': ('Schaltkreis|Strobo', 'Transition Effects|Noisescapes'), 'Tonriser': ('Schaltkreis|Studio A', 'Transition Effects'), 'Stotterriser': ('Schaltkreis|Strobo', 'Transition Effects|Arp + BPM'), 'Downlifter': ('Schaltkreis|Strobo', 'Transition Effects|Noisescapes'),
 'Impact': ('Neonleinwand|Schaltkreis', 'Hits + Stabs|Transition Effects'), 'Wusch': ('Schaltkreis|Neonleinwand', 'Transition Effects'), 'Braam': ('Neonleinwand|Starkstrom', 'Hits + Stabs|Distortion'), 'Rückwärtsschlag': ('Schaltkreis|Studio A', 'Transition Effects'), 'Holzschlag': ('Rohmaterie|Kammerspiel', 'Hits + Stabs|Percussive Organic'),
 # textures
 'Drone': ('Neonleinwand|Schwerelos', 'Textures Soundscapes'), 'Unruhe': ('Neonleinwand|Petrischale', 'Textures Playable'), 'Schimmer': ('Schwerelos|Glasfaser', 'Textures Playable'), 'Vinylnebel': ('Bandsalat|Glut', 'Textures Playable|Retro'), 'Tiefsee': ('Schwerelos|Neonleinwand', 'Textures Soundscapes'),
 'Netzbrummen': ('Schaltkreis|Rohmaterie', 'Noisescapes|Textures Soundscapes'), 'Datenstrom': ('Kellerlabor|Schaltkreis', 'Noisescapes|Electronic Chaos'), 'Klangteppich': ('Schwerelos|Glut', 'Textures Soundscapes|Synth Long'), 'Obertonnebel': ('Schwerelos|Petrischale', 'Textures Soundscapes|Textures Playable'),
}

def place(noun, genres):
    """(worlds, classics) of a sound; raises when a kind of sound has not been filed"""
    w, c = T[noun]
    w = SCENE[genres[0]] if w == S else w
    # genre-defined sounds also appear in the worlds of their other genres' scenes
    if T[noun][0] == S:
        w = '|'.join(dict.fromkeys(SCENE[g] for g in genres[:2]))
    assert all(x in WORLDS for x in w.split('|')), (noun, w)
    assert all(x in CLASSICS for x in c.split('|')), (noun, c)
    return w, c
