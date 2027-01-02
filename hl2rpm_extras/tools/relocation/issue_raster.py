"""The worn CRT at the distribution point, at the size of the emitted raster.

One common graticule, service number and typeface. The central stencil
changes with the physical transaction. Brightness, shape and wording
distinguish a returned stub even without colour.
"""
from issue_display import PANELS


# A transaction can straddle closing time. Its instructions apply on
# either shift, so only the idle display should carry service hours.
PROMPT = {"packet": "TAKE PACK", "reject": "TAKE CARD"}


def raster(code):
    from PIL import Image, ImageDraw
    from signshop import inscription, np

    if code not in PANELS:
        raise ValueError(code)
    top = (174, 214, 222)
    cool = (93, 173, 219)
    ink = (11, 26, 40)
    line = (54,115,146)
    amber = (238,155,69)
    warn = code in ("reject","priority")
    signal = amber if warn else (190,226,222)
    img = Image.new("RGB", (256,512), ink)
    pen = ImageDraw.Draw(img)
    def type_in(rect, caption, colour=top):
        inscription(img, rect, caption, colour, "arialbd.ttf", gap=2)
    # A fixed mask bonded to the housing. The return lead obscures
    # the upper left and the terminal block sits below the active area.
    pen.polygon([(9,47),(34,21),(245,21),(245,137),(215,167),
                 (23,167),(9,153)], fill=(19,53,84))
    pen.line([(10,356),(10,48),(36,22),(246,22)],fill=cool,width=3)
    pen.line([(17,294),(17,52),(38,31),(111,31)],fill=line,width=2)
    pen.line([(10,410),(10,449),(43,481),(227,481)],fill=line,width=4)
    pen.line([(244,119),(244,453),(214,472),(48,472)],fill=cool,width=2)
    pen.rectangle((139,25,244,57),fill=cool)
    type_in((46,36,110,55),"CITY",cool)
    type_in((173,29,217,53),"27",ink)
    type_in((27,78,228,116),"RATIONS")
    for k in range(22):
        x = 30+9*k
        pen.line([(x,130),(x,141 if k%4 else 152)], fill=line,width=3)
    # A hard silhouette remains readable through the arch at the steps.
    if code == "packet":
        pen.polygon([(51,207),(126,173),(204,212),(130,245)],fill=signal)
        pen.polygon([(51,216),(123,251),(123,327),(51,290)],fill=cool)
        pen.polygon([(133,251),(204,221),(204,294),(133,327)],fill=signal)
        pen.line([(89,192),(165,228),(165,262)],fill=ink,width=9)
    elif code == "priority":
        # The second channel needs an additional entitlement.
        pen.arc((83,186,173,272),180,360,fill=signal,width=15)
        pen.rectangle((83,227,97,251),fill=signal)
        pen.rectangle((159,227,173,251),fill=signal)
        pen.rectangle((65,240,191,312),fill=signal)
        pen.ellipse((116,253,140,277),fill=ink)
        pen.rectangle((124,273,132,296),fill=ink)
    else:
        # A meal stub has a tear-off counterfoil, punched holes and a
        # cropped corner on Klara's rejected ticket. The other side of
        # the bridge carries the machine, to the left of arriving players.
        mark = line if warn else cool
        edge = [(75,190),(182 if warn else 216,190)]
        if warn:
            edge += [(216,224)]
        pen.polygon(edge+[(216,309),(75,309)],fill=mark)
        for y in (191,308):
            pen.ellipse((161,y-10,181,y+10),fill=ink)
        for y in range(211,296,15):
            pen.rectangle((168,y,174,y+7),fill=ink)
        for x in (94,119,144):
            pen.ellipse((x-6,207,x+6,219),fill=ink)
        for y in (230,264):
            pen.rectangle((88,y,149,y+13),fill=ink)
        pen.rectangle((88,287,127,293),fill=ink)
        if not warn:
            pen.polygon([(10,250),(49,214),(49,235),(68,235),
                         (68,265),(49,265),(49,286)],fill=top)
        if warn:
            pen.line([(56,181),(205,323)],fill=signal,width=19)
            pen.line([(201,181),(52,323)],fill=signal,width=19)
    pen.polygon([(22,347),(224,347),(234,357),(234,397),(32,397),(22,387)],fill=signal)
    type_in((35,358,222,385),
            dict(public="QUEUE",priority="PRIORITY",packet="ISSUED",reject="REFUSED")[code],ink)
    if code in PROMPT:
        type_in((32,420,224,449),PROMPT[code])
    else:
        start, end = ("18","06") if code == "priority" else ("06","18")
        type_in((43,418,103,450),start)
        type_in((150,418,211,450),end)
        pen.rectangle((115,432,138,436),fill=top)
    y, x = np.mgrid[:512,:256].astype(np.float32)
    edge = np.clip(1.-.16*((x-128.)/128.)**2-.14*((y-256.)/256.)**2,.0,1.)
    # Fine raster lines disappear in the mip chain. They are fixed
    # to the screen, including while the camera or the sun moves.
    beam = np.where(y%4==1,.83,1.)*edge
    rgb = np.asarray(img,dtype=np.float32)*beam[...,None]
    mask = np.clip((rgb.max(axis=2)-18.)*2.6,0,228)
    return np.dstack((rgb,mask)).astype(np.uint8)


def texturegroup():
    layers = ['    { "west_signal_'+p+'" }' for p in PANELS]
    return '$texturegroup "readout"\n{\n'+"\n".join(layers)+'\n}\n'
