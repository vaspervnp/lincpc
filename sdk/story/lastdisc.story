"""The last disc: a small adventure that comes with `story` (plan item 250). tools/mkstory.py makes the story file of it"""
release = 1
serial = "270101"

here = shop
score = 0
moves = 0
lamp_ok = 0
verb = 0
noun = 0
second = 0
count = 0
over = 0
dark = 0
buf = bytes(64)
parse = bytes(48)

flags("light take open box fixed on seen lock door read wear")

# ---- the places
thing(street, "Old Street", 0, has="light", north=shopdoor, desc="It is night, and raining. Number 9, to the north, is a repair shop: RADIO TV COMPUTERS, in letters of another age. Its door is green.")
thing(shop, "The shop", 0, has="light", south=shopdoor, east=workshop, up=attic, down=cellar, desc="Shelves to the ceiling, with radios that nobody came back for. A door leads east to the workshop, a ladder up, and stone steps down. The street is to the south.")
thing(workshop, "The workshop", 0, has="light", west=shop, north=yard, desc="A bench under a lamp, and the smell of solder. The shop is to the west and a yard to the north.")
thing(yard, "The yard", 0, has="light", south=workshop, desc="Four walls and a square of wet sky. Crates stand under a small roof. The workshop is to the south.")
thing(attic, "The attic", 0, has="light", down=shop, desc="A skylight, a beam, and the dust of thirty years. The ladder goes down.")
thing(cellar, "The cellar", 0, up=shop, desc="Cardboard boxes, each with the name of a year. The steps go up.")
thing(store, "", 0)

# ---- the things
thing(you, "yourself", street, words="me myself self")
thing(shopdoor, "green door", 0, has="fixed door lock", words="door green", desc=x_door)
thing(pot, "flowerpot", street, has="fixed box", words="flowerpot pot flower", desc="A pot with a dead geranium. It stands a little crooked.")
thing(key, "brass key", 0, has="take", words="key brass", desc="Small, and worn by many years in one pocket.")
thing(letter, "letter", you, has="take read", words="letter paper note", desc="'You were the only one who ever finished my game. I lost every copy of it but one, and that is somewhere in the shop, as I am not. Play it once more for me, and it is yours. - Andreas'")
thing(radio, "radio", shop, has="fixed", words="radio radios shelf shelves", desc="One of them has its back off. Its batteries look new.")
thing(batteries, "pair of batteries", shop, has="take", words="batteries battery", desc="Two, and they are good.")
thing(computer, "computer", workshop, has="fixed", words="computer cpc amstrad keyboard", desc=x_computer)
thing(drive, "disc drive", workshop, has="fixed box open", words="drive slot motor belt", desc=x_drive)
thing(crates, "crates", yard, has="fixed", words="crates crate newspapers bundle", desc="Milk crates, and a bundle of newspapers with a rubber band around it.")
thing(band, "rubber band", yard, has="take", words="band rubber", desc="Still good. It is about as wide as a coin.")
thing(milk, "bottle of milk", yard, has="take", words="milk bottle", desc="Cold, and not open.")
thing(torch, "torch", attic, has="take", words="torch flashlight", desc=x_torch)
thing(cable, "power cable", attic, has="take", words="cable lead plug power", desc="Grey, with a plug of the old kind.")
thing(cat, "black cat", cellar, has="fixed", words="cat", desc="It sits on a box that says 1986, and looks at you as if you owed it something.")
thing(box, "box of 1986", cellar, has="fixed box", words="box boxes 1986", desc=x_box)
thing(disc, "disc", box, has="take read", words="disc disk floppy", desc="Three inches of hard plastic. On the label, in pencil: THE LAST DISC. SIDE A. RUN ME.")


def main():
    print("\n\nThe rain has not stopped since you read the letter.\n\n")
    move(you, street)
    here = street
    print("THE LAST DISC\nA small adventure for LinCPC. Type HELP if you are new to this.\n\n")
    look()
    while not over:
        turn()
    print("\nThe end: ", score, " points of 60, in ", moves, " moves.\n")
    while True:
        print("\nRESTART, RESTORE or QUIT? ")
        line()
        if verb == W("quit") or verb == W("q"):
            quit()
        if verb == W("restart"):
            restart()
        if verb == W("restore"):
            if restore() == 0:
                print("There is no such game.\n")


def line():
    buf[0] = 60
    parse[0] = 10
    read(buf, parse)
    count = parse[1]
    verb = 0
    if count:
        verb = getword(parse + 2)


def turn():
    print("\n>")
    line()
    if count == 0:
        print("Say something.\n")
        return
    if verb == 0:
        print("I do not know the word \"")
        show(0)
        print("\".\n")
        return
    if find() == 0:
        return
    if walk(verb):
        moves += 1
        return
    act()
    if cat_near():
        pass


def show(k):
    n = parse[4 + k * 4]
    a = parse[5 + k * 4]
    for i in range(n):
        print(chr(buf[a + i]))


def find():
    """the one or two things that the line names: 0, it cannot be done"""
    noun = 0
    second = 0
    for k in range(1, count):
        w = getword(parse + 2 + k * 4)
        if w == 0:
            print("I do not know the word \"")
            show(k)
            print("\".\n")
            return 0
        if w in (W("the"), W("a"), W("an")) or w in (W("in"), W("on"), W("off")) or w in (W("into"), W("to"), W("with")):
            continue
        if w in (W("at"), W("under"), W("all")) or w in (W("and"), W("it"), W("up")) or w in (W("down"), W("onto"), W("out")):
            continue
        if direction(w):
            continue
        o = thing_of(w)
        if o == 0:
            if verb in (W("go"), W("walk"), W("type")):
                continue
            print("You see no such thing here.\n")
            return 0
        if noun == 0 or noun == o:
            noun = o
        else:
            second = o
    return 1


def thing_of(w):
    for o in range(1, disc + 1):
        n = proplen(o, words) / 2
        for i in range(n):
            if propword(o, words, i) == w:
                if near(o):
                    return o
    return 0


def near(o):
    if o == you:
        return 1
    if o == shopdoor:
        return here in (street, shop)
    p = parent(o)
    if p == you:
        return 1
    if dark_here():
        return 0
    if p == here:
        return 1
    if p and has(p, open):
        return parent(p) == here
    return 0


def dark_here():
    if has(here, light):
        return 0
    if has(torch, on) and parent(torch) in (you, here):
        return 0
    return 1


def direction(w):
    if w in (W("north"), W("n")):
        return 1
    if w in (W("south"), W("s")):
        return 2
    if w in (W("east"), W("e")):
        return 3
    if w in (W("west"), W("w")):
        return 4
    if w in (W("up"), W("u")):
        return 5
    if w in (W("down"), W("d")):
        return 6
    return 0


def walk(w):
    d = direction(w)
    if d == 0:
        if w in (W("go"), W("walk"), W("climb")):
            for k in range(1, count):
                if d == 0:
                    d = direction(getword(parse + 2 + k * 4))
            if d == 0:
                print("Which way?\n")
                return 1
        else:
            return 0
    to = 0
    if d == 1:
        to = prop(here, north)
    if d == 2:
        to = prop(here, south)
    if d == 3:
        to = prop(here, east)
    if d == 4:
        to = prop(here, west)
    if d == 5:
        to = prop(here, up)
    if d == 6:
        to = prop(here, down)
    if to == 0:
        print("There is no way there.\n")
        return 1
    if to == shopdoor:
        if not has(shopdoor, open):
            print("The green door is closed.\n")
            return 1
        to = shop
        if here == shop:
            to = street
    here = to
    move(you, here)
    look()
    return 1


def points(n):
    score += n


def look():
    if dark_here():
        print("It is dark here. You hear something breathe, slowly.\n")
        return
    print(name(here), "\n", text(prop(here, desc)), "\n")
    o = child(here)
    while o:
        if not has(o, fixed) and o != you:
            if o == batteries and not has(o, seen):
                print("There are batteries in one of the radios.\n")
            else:
                print("There is a ", name(o), " here.\n")
        if o in (cat, computer):
            print("There is a ", name(o), " here.\n")
        if o == drive:
            print("Beside it is a ", name(o), ".\n")
        o = sibling(o)
    if here == shop or here == street:
        print("The green door is ")
        if has(shopdoor, open):
            print("open.\n")
        else:
            print("closed.\n")


def cat_near():
    if here == cellar and dark_here() == 0 and parent(cat) == cellar:
        if random(4) == 1:
            print("The cat yawns.\n")
    return 0


def x_door():
    print("Green paint, and a brass lock. It is ")
    if has(shopdoor, open):
        print("open.\n")
    else:
        print("closed.\n")


def x_torch():
    print("A torch of black rubber. ")
    if has(torch, on):
        print("It is on.\n")
    else:
        if lamp_ok:
            print("It is off.\n")
        else:
            print("It has no batteries.\n")


def x_computer():
    print("A CPC 6128 with a green screen. ")
    if parent(cable) == computer:
        print("It is plugged in, and says Ready.\n")
    else:
        print("Its power cable is missing.\n")


def x_drive():
    if parent(band) == drive:
        print("It has a rubber band for a belt, which will do. ")
    else:
        print("You look in the slot: the belt of its motor has turned to tar. They all do. ")
    if parent(disc) == drive:
        print("The disc is in it.\n")
    else:
        print("There is no disc in it.\n")


def x_box():
    if parent(cat) == cellar:
        print("There is a cat on it.\n")
        return
    if has(box, open):
        print("It is full of cables and manuals.")
        if parent(disc) == box:
            print(" There is a disc among them.")
        print("\n")
    else:
        print("It is closed.\n")


def need():
    if noun:
        return 1
    print("What do you want to do that to?\n")
    return 0


def describe(o):
    a = prop(o, desc)
    if o in (shopdoor, torch) or o in (computer, drive, box):
        call(a)
    else:
        if a:
            print(text(a), "\n")
        else:
            print("There is nothing special about it.\n")


def act():
    v = verb
    moves += 1
    if v in (W("look"), W("l")):
        if noun:
            describe(noun)
        else:
            look()
    elif v in (W("examine"), W("x"), W("search")):
        if need():
            describe(noun)
            if noun == pot and parent(key) == 0:
                print("Under it there is a brass key.\n")
                move(key, street)
    elif v == W("read"):
        if need():
            describe(noun)
    elif v in (W("inventory"), W("i")):
        carried()
    elif v in (W("take"), W("get")):
        if need():
            taking()
    elif v == W("drop"):
        if need():
            if parent(noun) == you:
                move(noun, here)
                print("Dropped.\n")
            else:
                print("You do not have that.\n")
    elif v in (W("open"), W("unlock")):
        if need():
            opening()
    elif v == W("close"):
        if need():
            if noun in (shopdoor, box):
                lose(noun, open)
                print("Closed.\n")
            else:
                print("That does not close.\n")
    elif v in (W("move"), W("lift"), W("push")):
        if need():
            if noun == pot and parent(key) == 0:
                print("Under it there is a brass key.\n")
                move(key, street)
            else:
                print("Nothing happens.\n")
    elif v in (W("put"), W("insert"), W("plug")) or v in (W("give"), W("feed"), W("use")):
        if need():
            putting()
    elif v in (W("light"), W("turn"), W("switch")):
        if need():
            lighting()
    elif v in (W("run"), W("play"), W("type")):
        running()
    elif v == W("score"):
        moves -= 1
        print("You have ", score, " points of 60, in ", moves, " moves.\n")
    elif v in (W("wait"), W("z")):
        print("Time passes. The rain does not.\n")
    elif v in (W("pet"), W("stroke")):
        if noun == cat:
            print("It lets you. It does not move.\n")
        else:
            print("Better not.\n")
    elif v == W("help"):
        moves -= 1
        print("Tell me what to do in a few words: LOOK, GO NORTH (or N), TAKE KEY, EXAMINE DOOR (or X DOOR), OPEN BOX, PUT KEY IN POT, INVENTORY (or I). SAVE keeps the game and RESTORE takes it up again; QUIT ends it.\n")
    elif v == W("save"):
        moves -= 1
        r = save()
        if r == 0:
            print("It could not be kept.\n")
        else:
            print("Done.\n")
            if r == 2:
                look()
    elif v == W("restore"):
        moves -= 1
        if restore() == 0:
            print("There is no such game.\n")
    elif v == W("restart"):
        restart()
    elif v in (W("quit"), W("q")):
        quit()
    else:
        print("That is not something you can do here.\n")


def carried():
    o = child(you)
    if o == 0:
        print("You have nothing.\n")
        return
    print("You have:\n")
    while o:
        print("  a ", name(o))
        if o == torch and has(torch, on):
            print(" (it is on)")
        print("\n")
        o = sibling(o)


def taking():
    if parent(noun) == you:
        print("You have it already.\n")
        return
    if not has(noun, take):
        if noun == cat:
            print("The cat does not agree.\n")
        else:
            print("You cannot take that.\n")
        return
    if not has(noun, seen):
        give(noun, seen)
        if noun in (key, disc):
            points(10)
    move(noun, you)
    print("Taken.\n")


def opening():
    if noun == shopdoor:
        if has(shopdoor, open):
            print("It is open.\n")
            return
        if has(shopdoor, lock):
            if parent(key) != you:
                print("It is locked.\n")
                return
            lose(shopdoor, lock)
            print("The key turns as if it had been waiting. ")
            points(10)
        give(shopdoor, open)
        print("The door opens.\n")
    elif noun == box:
        if parent(cat) == cellar:
            print("The cat is sitting on it, and has no plans to leave.\n")
            return
        give(box, open)
        x_box()
    elif noun == milk:
        print("You are not thirsty. Somebody else may be.\n")
    else:
        print("That does not open.\n")


def putting():
    if noun == band and second == 0 or noun == band and second == drive:
        if near(drive) and parent(band) == you:
            move(band, drive)
            points(10)
            print("You lift the lid, pull out the old belt and put the rubber band around the two wheels. It turns.\n")
            return
    if noun == batteries:
        if parent(batteries) == you and near(torch):
            remove(batteries)
            lamp_ok = 1
            print("The batteries go into the torch.\n")
            return
    if noun == torch and second == batteries:
        noun = batteries
        second = torch
        putting()
        return
    if noun == milk or noun == cat and second == milk:
        if near(cat) and parent(milk) == you:
            remove(milk)
            move(cat, yard)
            points(10)
            print("You open the bottle and pour a little on the step. The cat drinks, thinks, and goes up the steps and away.\n")
            return
    if noun == cable or noun == computer and second == cable:
        if near(computer) and parent(cable) == you:
            move(cable, computer)
            print("The computer wakes up. Ready, it says, and after all these years you believe it.\n")
            return
    if noun == disc:
        if near(drive) and parent(disc) == you:
            move(disc, drive)
            print("It goes in with a click.\n")
            return
    if noun == key and second == shopdoor:
        noun = shopdoor
        opening()
        return
    if parent(noun) != you:
        print("You do not have that.\n")
    else:
        print("That leads to nothing.\n")


def lighting():
    if noun == torch:
        if lamp_ok == 0:
            print("It has no batteries.\n")
            return
        if has(torch, on):
            lose(torch, on)
            print("It is off.\n")
            return
        give(torch, on)
        print("It is on.\n")
        if not has(here, light):
            look()
        return
    if noun == computer:
        if parent(cable) == computer:
            print("It is on.\n")
        else:
            print("Nothing: it has no power.\n")
        return
    print("That has no switch.\n")


def running():
    if near(computer) == 0:
        print("On what?\n")
        return
    if parent(cable) != computer:
        print("The computer has no power.\n")
        return
    if parent(disc) != drive:
        print("Drive A: disc missing, says the computer.\n")
        return
    if parent(band) != drive:
        print("The motor hums, and the disc does not turn. Retry, Ignore or Cancel?\n")
        return
    points(10)
    print("The drive turns. The border flashes, a title comes up in sixteen colours, and a tune that you had forgotten that you knew. At the bottom of the screen: FOR THE ONLY ONE WHO EVER FINISHED IT.\n\nOutside, the rain has stopped.\n")
    over = 1
