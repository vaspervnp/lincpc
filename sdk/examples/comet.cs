// comet.cs - catch the stars that fall, dodge the rocks: a game in Mode 0, the whole screen, with
// the SDK's library LinCPC.Graphics (docs/GAMES.md). The same game as comet.cpp.
//
//     tools/lcs.py sdk/examples/comet.cs sdk/examples/comet/Items.cs sdk/examples/comet/Ship.cs -o COMETCS
//
// The keys: the cursor keys, Z and X, or the joystick move the ship; ESC ends the game; SPACE or fire
// starts another after the last ship. With sound (LinCPC.Audio): a star chirps, a rock crashes, and a
// game begins and ends with a few notes. A star is
// 10 points; a rock costs one of the three ships. The more points, the faster they fall and the more
// of them there are.
//
// Items.cs and Ship.cs are the pictures sdk/examples/comet/items.png and ship.png, made into C# by
// tools/mksprite.py --cs (Makefile: sprites). The screen is black, so a sprite needs no mask: it is
// drawn whole with Screen.Blit, and what it leaves behind as it moves is blanked with Screen.Fill.
using System;
using LinCPC.Graphics;
using LinCPC.Audio;

try
{
    Screen.Open(0);
}
catch (InvalidOperationException e)
{
    Console.WriteLine("comet: " + e.Message);
    return 1;
}
var game = new Game();
while (game.Play())
    ;
Screen.Close();
Console.WriteLine($"comet: {game.Best} points at best");
return 0;

class Game
{
    const int Top = 16, ShipY = 188, Most = 6, Star = 0, Rock = 1;

    int[] x = new int[Most], y = new int[Most], kind = new int[Most];
    int shipX, score, lives, speed, count, flash;
    Random random = new Random();
    public int Best;

    public Game()
    {
        Screen.SetInk(1, Colour.BrightYellow);
        Screen.SetInk(2, Colour.BrightCyan);
        Screen.SetInk(3, Colour.BrightRed);
        Screen.SetInk(4, Colour.BrightWhite);
        Screen.SetInk(5, Colour.Orange);
        Screen.SetInk(6, Colour.PastelBlue);
        Screen.SetInk(7, Colour.Mauve);
    }

    void PutItem(int i)
    {
        if (y[i] >= Top)
            Screen.Blit(Screen.At(x[i], y[i]), Items.Data, kind[i] * Items.Size, Items.W, Items.H);
    }

    void NewItem(int i)
    {
        x[i] = random.Next(80 - Items.W);
        y[i] = Top - Items.H - random.Next(80);     // above the field: they come one by one
        kind[i] = random.Next(3) == 0 ? Rock : Star;
    }

    void PutShip() { Screen.Blit(Screen.At(shipX, ShipY), Ship.Data, 0, Ship.W, Ship.H); }

    // "00120 ^^    00300": the score, the ships left, the best
    void PutScore()
    {
        string line = score.ToString("D5") + " " + new string('^', lives) + new string(' ', 6 - lives) + Best.ToString("D5");
        Screen.Text(Screen.At(0, 0), line, 1, 0);
    }

    void Redraw()                       // all of it: at the start, and when the screen was lost
    {
        Screen.Fill(Screen.At(0, 0), 0, 80, 200);
        PutScore();
        Screen.Fill(Screen.At(0, Top - 4), Screen.Pen(6), 80, 1);
        for (int i = 0; i < count; i++)
            PutItem(i);
        PutShip();
    }

    byte[] tune = new byte[4 * Sound.NoteSize];

    void Jingle(bool down)              // C5 E5 G5 at the start; down: G4 E4 C4 C3 at the end
    {
        int[] up = { 0, 4, 7 };
        int n = down ? 4 : 3;
        for (int i = 0; i < n; i++)
        {
            if (!down)
                Sound.SetNote(tune, i, Sound.Pitch(5, up[i]), 0, 11, 0, 6, 0);
            else if (i < 3)
                Sound.SetNote(tune, i, Sound.Pitch(4, up[2 - i]), 0, 12, 0, 12, 0);
            else
                Sound.SetNote(tune, i, Sound.Pitch(3, 0), 0, 12, 3, 40, 0);
        }
        Sound.Stop(1);
        Sound.Play(0, tune, 0, n);
    }

    byte[] note = new byte[Sound.NoteSize];

    void Chirp()                        // a star: a tone that rises
    {
        Sound.SetNote(note, 0, 180, 0, 13, 1, 10, -12);
        Sound.Stop(1);
        Sound.Play(0, note);
    }

    void Crash()                        // a rock: a noise, and a tone that falls
    {
        Sound.Noise(2, 24, 30, 15);
        Sound.SetNote(note, 0, 500, 0, 13, 2, 20, 25);
        Sound.Play(1, note);
    }

    void Border(Colour colour, int frames)
    {
        Screen.SetBorder(colour);
        flash = frames;
    }

    static bool Pressed(Key a, Key b, Key c) => Keyboard.IsDown(a) || Keyboard.IsDown(b) || Keyboard.IsDown(c);

    // one game; false when the player has had enough (ESC)
    public bool Play()
    {
        score = 0;
        lives = 3;
        speed = 1;
        count = 3;
        shipX = 36;
        for (int i = 0; i < Most; i++)
            NewItem(i);
        Redraw();
        Jingle(false);
        while (lives > 0)
        {
            if (Screen.Wait())
                Redraw();
            if (flash > 0 && --flash == 0)
                Screen.SetBorder(Colour.Black);
            Keyboard.Read();
            if (Keyboard.IsDown(Key.Esc))
                return false;
            int step = 0;
            if (Pressed(Key.Left, Key.Z, Key.JoyLeft) && shipX > 0)
                step = -1;
            if (Pressed(Key.Right, Key.X, Key.JoyRight) && shipX < 80 - Ship.W)
                step = 1;
            if (step != 0)              // blank the column it leaves, draw it one byte on
            {
                Screen.Fill(Screen.At(step > 0 ? shipX : shipX + Ship.W - 1, ShipY), 0, 1, Ship.H);
                shipX += step;
                PutShip();
            }
            for (int i = 0; i < count; i++)
            {
                if (y[i] >= Top)        // blank the lines it leaves
                    Screen.Fill(Screen.At(x[i], y[i]), 0, Items.W, speed);
                y[i] += speed;
                if (y[i] + Items.H > ShipY + 2 && x[i] + Items.W > shipX + 1 && x[i] < shipX + Ship.W - 1)
                {
                    Screen.Fill(Screen.At(x[i], y[i]), 0, Items.W, Items.H);
                    if (kind[i] == Star)
                    {
                        score += 10;
                        Best = Math.Max(Best, score);
                        speed = Math.Min(4, 1 + score / 150);
                        count = Math.Min(Most, 3 + score / 100);
                        Border(Colour.BrightYellow, 3);
                        Chirp();
                    }
                    else
                    {
                        lives--;
                        Border(Colour.BrightRed, 3);
                        Crash();
                    }
                    PutScore();
                    PutShip();
                    NewItem(i);
                }
                else if (y[i] + Items.H > 200)
                {
                    Screen.Fill(Screen.At(x[i], y[i]), 0, Items.W, 200 - y[i]);
                    NewItem(i);
                }
                else
                    PutItem(i);
            }
        }
        Screen.SetBorder(Colour.Black);
        Jingle(true);
        for (bool first = true; ; first = false)
        {
            if (Screen.Wait() || first)
            {
                PutScore();
                Screen.Text(Screen.At(20, 80), "GAME OVER", 3, 0);
                Screen.Text(Screen.At(0, 120), "SPACE:again ESC:end", 4, 0);
            }
            Keyboard.Read();
            if (Keyboard.IsDown(Key.Space) || Keyboard.IsDown(Key.Fire1) || Keyboard.IsDown(Key.Fire2))
                return true;
            if (Keyboard.IsDown(Key.Esc))
                return false;
        }
    }
}
