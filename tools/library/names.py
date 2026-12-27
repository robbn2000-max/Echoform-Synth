"""Word pools for preset names, grouped by musical mood."""
_w = lambda s: s.split()
WORDS = {
 'street': _w("""Asphalt Beton Blockparty Bordstein Hinterhof Neonreklame Nachtbus Hochhaus Laterne Kiosk Plattenbau Tiefgarage Betonwerk Graffiti Skyline Rolltor Parkdeck
   Gully Fahrstuhl Unterführung Basketball Goldkette Diamant Panther Kobra Tresor Hustle Samt Kingsize Blackout Kassenbon Zigarre Lowrider Turnhalle Chrom Bullet Puma Mitternacht
   Gangway Sirup Komet Wolfsrudel Zement Kartell Skorpion Rubin Titan Phantom Rauchzeichen Kaliber Monarch Schattenboxer Baustelle Granit Stahlkappe Eckhaus Räuber Vollmond Platin
   Eisblock Safari Gravur Zündung Bolzen Rottweiler Obsidian"""),
 'warm': _w("""Bernstein Kaffee Honig Sonntag Wollpulli Kamin Karamell Sepia Tagtraum Regentag Polaroid Dachboden Kassette Mokka Zimt Lavendel Abendrot Hängematte Teestube Kerzenlicht
   Pfirsich Sandstein Schaukelstuhl Flanell Fensterbank Altbau Vanille Pergament Nussbaum Herbstlaub Lesezeichen Tinte Kopfkissen Terrakotta Olive Ziegel Mandel Feige Safran Muskat
   Balkon Holzofen Postkarte Plattenkiste Sofaecke Milchglas Aprikose Moos Kastanie Oktober Seide Kakao Tonkrug Leinen Butterblume Nostalgie"""),
 'club': _w("""Neon Stroboskop Lichthof Tanzfläche Laserlicht Peaktime Nebelhalle Bunker Warehouse Kellertür Afterhour Mainstage Konfetti Euphorie Plasma Prisma Photon Turbine Reaktor Magnet
   Impuls Vektor Orbit Zenit Aurora Spektrum Katapult Feuerwerk Zündfunke Gipfel Horizont Supernova Pyro Kometenschweif Sonnenwind Adrenalin Fusion Quarz Kobalt Solar Nordstern Lichtjahr
   Hangar Umspannwerk Maschinenraum Druckwelle Schallmauer Dynamo Kolben Transistor Relais Drehstrom Frequenz Oszillator Zirkon Volt Ampere Starkstrom Generator Lichtbogen"""),
 'heavy': _w("""Abriss Säbelzahn Kettensäge Schrott Monster Bestie Presslufthammer Lawine Vulkan Magma Erdbeben Raubtier Hydra Kraken Mutant Panzer Schredder Hammerwerk Säure Gift Dschungel Wirbelsturm
   Kernschmelze Abgrund Klinge Rasierer Hornisse Python Kolosse Stahlwerk Walze Rammbock Donnerkeil Zerstörer Meteor Inferno Schwermetall Dornen Reißwolf Biest Hai Krater Berserker Zyklop
   Alarmstufe Vortex Schlund Fräse Zahnrad Eisbrecher Orkan Sturmtief Kobold Dynamit Rost Teer Basilisk Moloch Taifun Schrapnell"""),
 'space': _w("""Nebel Polarlicht Gletscher Monolith Kathedrale Ozean Abendstern Morgentau Tiefsee Eiszeit Tundra Andromeda Saturn Mondlicht Sternenstaub Wolkenmeer Fata-Morgana Echo Äther Halo Zeitlupe
   Kosmos Nordlicht Atlantis Sphäre Dämmerung Stille Firmament Schneesturm Nautilus Leuchtturm Meridian Pulsar Odyssee Asche Requiem Obelisk Gezeiten Milchstraße Kolibri Glühwurm Lagune
   Korallenriff Sonnenfinsternis Luftschloss Traumfänger Opal Saphir Jade Perlmutt Amethyst Horizontlinie Winterwald Brandung Archipel Zikade Labyrinth Ikarus Titania Elegie"""),
 'retro': _w("""Miami Videothek Arcade Sonnenbrille Sportwagen Flamingo Cabrio VHS Joystick Pixel Kopfhörer Highscore Palmenallee Sunset Chromdioxid Röhre Teletext Heimcomputer Neonpalme Rollschuh Jukebox
   Motorrad Leuchtreklame Synthwave Laserdisc Autokino Diskette Cockpit Nachtfahrt Bildröhre Flipper Testbild Kinoabend Tokio Cyber Hologramm Android Modem Radar Terminal Labor Zelle Raster
   Magenta Cyan Turbo Highway Quartzuhr Telespiel Roboter Schulterpolster Diskokugel Spielhalle Mixtape"""),
}
CLUSTER = {'Hip-Hop': 'street', 'Trap': 'street', 'Drill': 'street', 'Boom Bap': 'warm', 'Lo-Fi': 'warm', 'R&B': 'warm', 'Afro & Dancehall': 'warm', 'Pop': 'retro',
           'EDM': 'club', 'Future Bass': 'club', 'House': 'club', 'Techno': 'club', 'Trance': 'club', 'Hardstyle': 'heavy', 'Dubstep': 'heavy', 'Drum and Bass': 'heavy',
           'UK Garage': 'club', 'Synthwave': 'retro', 'Ambient': 'space', 'Cinematic': 'space', 'Metal': 'heavy'}
