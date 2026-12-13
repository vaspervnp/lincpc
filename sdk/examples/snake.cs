// snake.cs - the snake game: eat, grow, and do not run into the wall or into yourself.
// The same game as snake.cpp, written with nothing but .NET's Console, so the same file runs on a PC:
//
//     dotnet run snake.cs
//     tools/lcs.py sdk/examples/snake.cs -o SNAKECS
//
//     snakecs [1-6]            the speed to start at (1 if nothing is said)
//
// The keys: the cursor keys or W A S D turn the snake, P or the space bar stops the game until a key
// is pressed, Q or ESC ends it.
//
// A square of the field is two characters wide, because a character of the CPC's 80 column screen is
// twice as high as it is wide. The snake and the wall are blanks written black on white, which LinCPC
// shows in inverse video. The best score is kept in the file .snake of the player's home directory,
// the same file the C++ game keeps it in.
using System;
using System.IO;
using System.Threading;

int speed = 1;
if (args.Length > 0 && (!int.TryParse(args[0], out speed) || speed < 1 || speed > Game.Levels))
{
    Console.WriteLine("usage: snake [1-6]    the speed to start at");
    return 1;
}
var game = new Game(Console.WindowWidth, Console.WindowHeight, speed);
if (game.Width < 8 || game.Height < 5)
{
    Console.WriteLine("snake: the terminal is too small");
    return 1;
}
Console.TreatControlCAsInput = true;        // CTRL+C is a key here: the game ends and tidies up
Console.CursorVisible = false;
while (game.Play())
{
}
game.Keep();
Console.ResetColor();
Console.Clear();
Console.CursorVisible = true;
Console.WriteLine($"Snake: {game.Score} points. The best so far: {game.Best}.");
return 0;

// The field remembers the snake by itself: a square the snake lies on holds the direction in which
// the snake went on from there. So the tail finds its way by reading the square it leaves, and no
// list of the snake's squares is kept.
class Game
{
    public const int Levels = 6;
    const int MaxWidth = 37, MaxHeight = 21;        // the field in squares, on a terminal of 80 x 24
    const int Growth = 2, PerLevel = 4;
    const byte Empty = 0, Up = 1, Right = 2, Down = 3, Left = 4, Food = 5;
    static readonly int[] StepX = { 0, 0, 1, 0, -1 };
    static readonly int[] StepY = { 0, -1, 0, 1, 0 };

    public readonly int Width, Height;
    public int Score { get; private set; }
    public int Best { get; private set; }

    readonly byte[] grid;
    readonly int columns;                   // of the terminal
    readonly int first;                     // the speed a game begins at
    readonly string bestFile;
    int kept;                               // the best score as the file has it
    readonly Random dice = new Random();
    int headX, headY, tailX, tailY;
    int going;                              // where the snake is going
    int turn1, turn2;                       // turns the player asked for that are still to be made
    int grow;                               // squares the snake has still to grow
    int empty;                              // squares with nothing on them
    int eaten, level;
    int said;                               // the line of the field a message was written on

    public Game(int columns, int rows, int speed)
    {
        this.columns = columns;
        Width = Math.Min((columns - 1) / 2 - 2, MaxWidth);     // a wall of one square on each side
        Height = Math.Min(rows - 3, MaxHeight);                 // a line for the score, the wall above and below
        first = speed;
        grid = new byte[Math.Max(Width * Height, 1)];
        string home = Environment.GetEnvironmentVariable("HOME") ?? Environment.GetEnvironmentVariable("USERPROFILE") ?? ".";
        bestFile = Path.Combine(home, ".snake");
        try
        {
            if (File.Exists(bestFile) && int.TryParse(File.ReadAllText(bestFile).Trim(), out int found))
                Best = kept = found;
        }
        catch (IOException)
        {
        }
    }

    // ---- drawing ----
    static void Block(string text)          // the wall, the snake, the messages: black on white
    {
        Console.BackgroundColor = ConsoleColor.White;
        Console.ForegroundColor = ConsoleColor.Black;
        Console.Write(text);
        Console.ResetColor();
    }

    void Square(int x, int y)               // one square, as the field has it
    {
        Console.SetCursorPosition(x * 2 + 2, y + 2);
        byte what = grid[y * Width + x];
        if (x == headX && y == headY)
            Block("oo");                    // the head has eyes
        else if (what == Empty)
            Console.Write("  ");
        else if (what == Food)
            Console.Write("()");
        else
            Block("  ");
    }

    void Line(int y)
    {
        for (int x = 0; x < Width; x++)
            Square(x, y);
    }

    void Frame()
    {
        string wall = new string(' ', (Width + 2) * 2);
        Console.ResetColor();
        Console.Clear();
        Console.SetCursorPosition(0, 1);
        Block(wall);
        for (int y = 0; y < Height; y++)
        {
            Console.SetCursorPosition(0, y + 2);
            Block("  ");
            Console.SetCursorPosition(Width * 2 + 2, y + 2);
            Block("  ");
        }
        Console.SetCursorPosition(0, Height + 2);
        Block(wall);
    }

    void Status()
    {
        bool wide = columns >= 46;          // (in a window the line is short, and the numbers may grow)
        Console.SetCursorPosition(0, 0);
        Console.Write(wide ? " Snake   Score " : " Score ");
        Console.Write(Score);
        Console.Write(wide ? "   Best " : "  Best ");
        Console.Write(Best);
        Console.Write(wide ? "   Speed " : "  Speed ");
        Console.Write(level);
        Console.Write("  ");
        if (columns >= 78)
        {
            Console.SetCursorPosition(45, 0);
            Console.Write("Arrows or WASD   P pause   Q quit");
        }
    }

    void Say(string text)                   // a message in the middle of the field
    {
        int room = Width * 2;
        if (text.Length > room)
            text = text.Substring(0, room);
        said = Height / 2;
        if (said == headY)                  // not on top of the head: the player wants to see where it is
            said = said + 2 < Height ? said + 2 : said - 2;
        Console.SetCursorPosition(2 + (room - text.Length) / 2, said + 2);
        Block(text);
    }

    void Unsay() => Line(said);             // the field again where the message stood

    // ---- the game ----
    void Fresh()                            // a new game: the snake in the middle of an empty field
    {
        Array.Clear(grid, 0, grid.Length);
        headY = tailY = Math.Max(Height / 2 - 1, 0);    // (above the line the messages are written on)
        tailX = Width / 2 - 2;
        headX = tailX + 2;                  // three squares long, on its way to the right
        for (int x = tailX; x <= headX; x++)
            grid[headY * Width + x] = Right;
        going = Right;
        turn1 = turn2 = 0;
        grow = 0;
        empty = Width * Height - 3;
        eaten = 0;
        Score = 0;
        level = first;
        Frame();
        Line(headY);
        Status();
    }

    void Feed()                             // food on a square that is empty, wherever the dice say
    {
        if (empty <= 0)
            return;
        int at;
        do
            at = dice.Next(Width * Height);
        while (grid[at] != Empty);
        grid[at] = Food;
        empty--;
        Square(at % Width, at / Width);
    }

    void Turn(int to)                       // up to two turns wait for their step: "up, left" typed fast is both
    {
        int from = turn1 != 0 ? turn1 : going;
        if (to == from || to == ((from + 1) & 3) + 1)
            return;                         // straight on, or back into its own neck: not a turn
        if (turn1 == 0)
            turn1 = to;
        else if (turn2 == 0)
            turn2 = to;
    }

    bool Step()                             // false: the snake has hit something
    {
        if (turn1 != 0)
        {
            going = turn1;
            turn1 = turn2;
            turn2 = 0;
        }
        if (grow > 0)
            grow--;
        else                                // the tail goes on: the square it leaves says where to
        {
            int way = grid[tailY * Width + tailX];
            grid[tailY * Width + tailX] = Empty;
            empty++;
            Square(tailX, tailY);
            tailX += StepX[way];
            tailY += StepY[way];
        }
        int x = headX + StepX[going], y = headY + StepY[going];
        if (x < 0 || y < 0 || x >= Width || y >= Height)
            return false;                   // the wall
        byte was = grid[y * Width + x];
        if (was != Empty && was != Food)
            return false;                   // itself
        grid[headY * Width + headX] = (byte)going;
        grid[y * Width + x] = (byte)going;
        int oldX = headX, oldY = headY;
        headX = x;
        headY = y;
        Square(oldX, oldY);                 // where the head was is body now
        Square(x, y);
        if (was == Food)
        {
            Console.Beep();                 // the terminal's bell (on LinCPC the AY chip)
            grow += Growth;
            Score += level * 10;
            eaten++;
            if (eaten % PerLevel == 0 && level < Levels)
                level++;
            if (Score > Best)
                Best = Score;
            Feed();
            Status();
        }
        else
            empty--;
        return true;
    }

    // Write the best score down, if it is a new one: once a game, not at every bite (where the system
    // saves itself to an SD card, every change of a file is followed by such a save).
    public void Keep()
    {
        if (Best == kept)
            return;
        kept = Best;
        try
        {
            File.WriteAllText(bestFile, Best + "\n");
        }
        catch (IOException)                 // (a home that cannot be written to: the score lasts as long as the game)
        {
        }
        catch (UnauthorizedAccessException)
        {
        }
    }

    static bool Quits(ConsoleKeyInfo key) => key.Key == ConsoleKey.Q || key.Key == ConsoleKey.Escape || key.KeyChar == '\x03';

    public bool Play()                      // one game. false: the player wants no more
    {
        Keep();                             // (what the game before this one, or the one that was left, came to)
        Fresh();
        Say(" Press a key to start ");
        if (Quits(Console.ReadKey(true)))
            return false;
        Unsay();
        Feed();
        bool alive = true, won = false;
        while (alive && !won)
        {
            while (Console.KeyAvailable)
            {
                ConsoleKeyInfo key = Console.ReadKey(true);
                switch (key.Key)
                {
                    case ConsoleKey.UpArrow: case ConsoleKey.W: Turn(Up); break;
                    case ConsoleKey.DownArrow: case ConsoleKey.S: Turn(Down); break;
                    case ConsoleKey.LeftArrow: case ConsoleKey.A: Turn(Left); break;
                    case ConsoleKey.RightArrow: case ConsoleKey.D: Turn(Right); break;
                    case ConsoleKey.P: case ConsoleKey.Spacebar:
                        Say(" Paused: press a key ");
                        key = Console.ReadKey(true);
                        Unsay();
                        break;
                }
                if (Quits(key))
                    return false;
            }
            alive = Step();
            won = alive && empty == 0 && grow == 0;
            if (alive && !won)
                Thread.Sleep(180 - level * 20);     // 160 ms a step at speed 1, 60 at speed 6
        }
        if (!won)
            Console.Beep();
        Say(won ? " The field is full: you win! Again? (Y/N) " : " Game over. Again? (Y/N) ");
        Keep();
        while (true)
        {
            ConsoleKeyInfo key = Console.ReadKey(true);
            if (key.Key == ConsoleKey.Y || key.Key == ConsoleKey.Enter)
                return true;
            if (key.Key == ConsoleKey.N || Quits(key))
                return false;
        }
    }
}
