"""Additional scripted scenes. Only the two FlashRAM processes share a file."""
SCENES=[
    dict(name='door',pads=4,count=960,interval=32,
         events="1:45-63:START 1:137-273:FWD 1:274-297:SL 1:282-454:Z 1:411-606:FWD 1:479-502:A 1:535-834:Z 1:787-868:FWD 1:897-915:SL"),
    dict(name='phase2',pads=1,count=865,interval=40,
         events="1:40-59:DOWN 1:84-103:START 1:190-267:FWD 1:222-335:Z 1:336-350:L 1:407-419:L 1:465-479:START 1:616-634:B 1:665-702:SR 1:715-837:FWD+Z"),
    dict(name='pal',pads=1,count=390,interval=50,pal=True,
         events="1:45-63:START 1:150-250:FWD 1:210-342:Z"),
    dict(name='quad',pads=4,count=850,interval=40,
         events="1:42-60:UP 1:85-105:A 1:130-147:DOWN 1:165-184:DOWN 1:205-224:LEFT 1:250-270:START 1:435-610:Z+FWD 2:455-545:Z+CR 3:438-580:Z+CL 4:460-640:Z+BACK 2:550-616:FWD 1:664-708:SR+Z 4:642-708:SL+Z 3:650-750:FWD+Z"),
    dict(name='checkpoint',pads=1,count=760,interval=40,save=True,
         events="1:40-59:DOWN 1:84-103:START 1:330-423:Z 1:475-490:START 1:519-535:UP 1:562-580:UP 1:610-626:A 1:670-683:DOWN 1:714-726:A"),
    dict(name='resume',pads=1,count=540,interval=45,save=True,
         events="1:42-60:DOWN 1:85-105:START"),
    dict(name='no-pak',pads=4,count=100,interval=50,no_pak=True,
         events=""),
    dict(name='missing',pads=1,count=400,interval=100,
         events="1:35-55:UP 1:85-101:START"),
    dict(name='duel',pads=2,count=600,interval=50,
         events="1:35-55:UP 1:85-101:START 1:330-420:FWD+Z 2:355-395:CR+Z 2:410-465:FWD"),
    dict(name='trio',pads=3,count=600,interval=50,
         events="1:40-58:UP 1:85-106:A 1:130-149:DOWN 1:165-185:DOWN 1:206-225:RIGHT 1:250-268:START 1:435-516:FWD+Z 2:460-540:CR+Z 3:480-550:SL+Z"),
]

# Retain the exact 0.7 controller schedules, including pause and resume.
RDP_SCENES=[
    dict(name='phase2-rdp',pads=1,count=990,interval=50,
         events="1:40-59:DOWN 1:84-103:START 1:206-224:START 1:348-366:B "
                "1:392-412:L 1:426-448:CU 1:465-485:L 1:510-599:FWD 1:548-665:Z "
                "1:721-739:START 1:857-875:B 1:912-962:SR"),
    dict(name='duel-rdp',pads=2,count=680,interval=50,
         events="1:35-55:UP 1:85-101:START 1:202-220:START 1:337-355:B "
                "1:390-480:FWD+Z 2:415-455:CR+Z 2:470-525:FWD 1:520-572:SR+Z 2:533-605:Z"),
    dict(name='trio-rdp',pads=3,count=850,interval=50,
         events="1:40-58:UP 1:85-106:A 1:130-149:DOWN 1:165-185:DOWN 1:206-225:RIGHT 1:250-268:START "
                "1:385-403:START 1:527-545:B "
                "1:595-676:FWD+Z 2:620-700:CR+Z 3:640-710:SL+Z 1:716-795:Z+SR 3:743-814:FWD"),
]
