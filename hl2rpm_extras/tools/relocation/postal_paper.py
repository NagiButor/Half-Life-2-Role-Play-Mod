"""The cards in Lev's windows. Render the mixed sizes once, on a single sheet.

The crease comes from the paper stock. Position, curl, tacks and tears
belong to the individual meshes, not to the printing on the card.
"""
# 256 x 512 mill cards along the lower row. Two large leaves on top.
STOCK = {"addresses":(0,0,512,512), "departure":(512,0,1024,512),
         "returned":(0,512,256,1024), "walk":(256,512,512,1024),
         "train":(512,512,768,1024), "removal":(768,512,1024,1024)}


def paper(name, colour, fold):
    from PIL import Image
    import numpy as np
    from booking_paint import field
    a,b,c,d=STOCK[name]
    w,h=c-a,d-b
    grain=field("news"+name,(w,h))
    y,x=np.mgrid[:h,:w]
    seam=y-h*fold+2.6*grain(3,2)
    rim=np.minimum.reduce((x,w-x,y,h-y))
    fibers=grain(7,14)*5.7+grain(33,19)*4+grain(w,h)*6+grain(126,281)*4.
    fibers+=np.exp(-np.abs(seam)/4.5)*np.sign(seam)*21.
    fibers-=(31.+grain(61,73)*16)*np.exp(-rim/16.)
    damp=grain(4,4)*.06+np.square(y/h)*.085
    card=np.array(colour)+fibers[...,None]-damp[...,None]*[53,90,129]
    return Image.fromarray(card.clip(0,255).astype("uint8"))


def postal_atlas(print_type):
    from PIL import Image, ImageDraw
    pen=(44,48,59)
    red=(128,40,24)
    key=(63,59,48)
    board=Image.new("RGB",(1024,1024))
    # Place the original strokes on slightly different baselines.
    # The same writing in the front window and under the hood is Lev's.
    def hand(im,rows,font="segoeprb.ttf",ink=pen):
        for x,y,w,h,words in rows:
            print_type(im,(x,y,x+w,y+h),words,ink,font)
            if font=="Inkfree.ttf":
                # The fine pen stroke needs a second pass for mip one.
                print_type(im,(x+1,y,x+w+1,y+h),words,ink,font)
    def paste(name):
        a,b,_,_=STOCK[name]
        board.paste(p,(a,b))

    p=paper("addresses",(217,203,155),.56)
    d=ImageDraw.Draw(p)
    for y in range(84,492,46):
        d.line((9,y,503,y),(148,156,142),2)
    d.line((59,12,59,502),(185,117,94),2)
    hand(p,[(45,47,411,65,"First names"),
            (144,126,209,66,"only."),
            (34,257,446,68,"No addresses."),
            (70,368,299,51,"Ask inside."),
            (408,412,64,52,"L.")])
    d.line((70,337,236,336,418,329),pen,width=6)
    paste("addresses")

    p=paper("departure",(181,180,154),.35)
    d=ImageDraw.Draw(p)
    print_type(p,(30,31,327,60),"WEST STATION",key,"timesbd.ttf",gap=18)
    print_type(p,(392,33,474,56),"III",key,"timesbd.ttf",gap=39)
    d.line((16,70,497,70),key,3)
    for x in (23,112,385,486):
        d.line((x,81,x,473),key,2)
    for i in range(9):
        y=81+49*i
        d.line((23,y,486,y),key,2)
    for x,word,w in [(33,"NO",62),(134,"TRAIN",148),(407,"DEP",57)]:
        print_type(p,(x,95,x+w,114),word,key,"timesbd.ttf",gap=17)
    for i,(ref,train,hour) in enumerate((
            ("47","SERVICE","05.25"),("96","LOCAL","06.07"),("13","TRANSFER","07.16"),
            ("51","WORKS","08.40"),("22","MAIL","09.55"),("51","RETURN","12.40"))):
        y=146+49*i
        for x,word,w in ((42,ref,43),(126,train,len(train)*22),(395,hour,82)):
            print_type(p,(x,y,x+w,y+21),word,pen,"courbd.ttf")
        if ref!="13":
            d.line((30,y+15,190,y+13,478,y+6),red,5)
    d.ellipse((46,231,478,273),outline=red,width=5)
    paste("departure")

    p=paper("returned",(180,155,106),.48)
    d=ImageDraw.Draw(p)
    d.rectangle((12,17,244,490),outline=key,width=3)
    d.rectangle((16,21,240,69),fill=key)
    print_type(p,(28,32,226,57),"CITY   27",(203,189,143),gap=37)
    print_type(p,(31,89,225,118),"RETURN",key,"courbd.ttf",gap=20)
    print_type(p,(34,129,223,157),"TO SENDER",key,"courbd.ttf")
    for i,label in enumerate(("NOT KNOWN","REFUSED","RELOCATED","DECEASED")):
        y=215+38*i
        d.rectangle((29,y,47,y+18),outline=key,width=2)
        print_type(p,(61,y+2,61+len(label)*14,y+17),label,key,"courbd.ttf")
    d.line((26,304,33,311,67,269),red,7)
    print_type(p,(33,405,221,457),"0178",red,"courbd.ttf",gap=22)
    paste("returned")

    p=paper("walk",(209,200,176),.47)
    hand(p,[(33,45,180,61,"POST"),(42,127,158,40,"over the"),
            (11,207,234,44,"footbridge"),(31,324,195,38,"follow the"),
            (60,384,124,49,"rails")])
    ImageDraw.Draw(p).line((28,118,228,114),pen,4)
    paste("walk")

    p=paper("train",(137,168,159),.71)
    hand(p,[(25,53,132,43,"Mum,"),(24,137,206,46,"I came on"),
            (40,204,189,49,"the 7.16."),(24,292,148,46,"Ask for"),
            (47,366,144,60,"Jan.")],font="Inkfree.ttf")
    paste("train")

    p=paper("removal",(196,180,142),.29)
    d=ImageDraw.Draw(p)
    print_type(p,(25,37,231,91),"NOTICE",key,"timesbd.ttf",gap=10)
    d.line((14,111,242,111),key,4)
    for i,s in enumerate(("No further","editions","will be","printed at","this office.")):
        print_type(p,(27,145+42*i,28+16*len(s),166+42*i),s,key,"cour.ttf")
    d.line((25,380,232,380),key,2)
    print_type(p,(29,425,227,446),"EVENING POST",key,"timesbd.ttf")
    paste("removal")
    return board
