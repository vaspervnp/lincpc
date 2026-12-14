// Gen.cs - made by tools/vrouves.py from VrouvesCPC's generator: do not edit.
// The numbers of what the data files (data/*.DAT) hold.
static class Glyph
{
    public const int Space = 0;
    public const int Zero = 27;
    public const int Slash = 46;
    public const int Plus = 52;
    public const int Minus = 45;
    public const int Percent = 54;
    public const int Colon = 39;
    public const int Count = 70;
}
static class Spr
{
    public const int Cretan = 0;
    public const int Yiayia = 1;
    public const int Bride = 2;
    public const int Psssst = 3;
    public const int Cauldron = 4;
    public const int Baker = 5;
    public const int CauldronX = 6;
    public const int DroneA = 7;
    public const int DroneB = 8;
    public const int GuardA = 9;
    public const int GuardB = 10;
    public const int TankVa = 11;
    public const int TankVb = 12;
    public const int TankLa = 13;
    public const int TankLb = 14;
    public const int Bullet = 15;
    public const int Pistol = 16;
    public const int PistolCrit = 17;
    public const int Laser = 18;
    public const int Dakos = 19;
    public const int SparkA = 20;
    public const int SparkB = 21;
    public const int PuffA = 22;
    public const int PuffB = 23;
    public const int BashA = 24;
    public const int BashB = 25;
    public const int PoofA = 26;
    public const int PoofB = 27;
    public const int BoomA = 28;
    public const int BoomB = 29;
    public const int ZapA = 30;
    public const int CursorOk = 31;
    public const int CursorOkB = 32;
    public const int CursorBad = 33;
    public const int FlagA = 34;
    public const int FlagB = 35;
    public const int Lyra = 36;
    public const int NoteA = 37;
    public const int NoteB = 38;
    public const int Shepherd = 39;
    public const int Priest = 40;
    public const int Stone = 41;
    public const int GuardAL = 42;
    public const int GuardBL = 43;
    public const int TankLaL = 44;
    public const int TankLbL = 45;
    public const int Count = 46;
}
static class Str
{
    public const int STitle = 0;
    public const int SLanghint = 1;
    public const int SWave = 2;
    public const int SFunds = 3;
    public const int SHp = 4;
    public const int SNext = 5;
    public const int SGo = 6;
    public const int SPause = 7;
    public const int SReady = 8;
    public const int SSell = 9;
    public const int SName1 = 10;
    public const int SName2 = 11;
    public const int SName3 = 12;
    public const int SName4 = 13;
    public const int SName5 = 14;
    public const int SName6 = 15;
    public const int SName7 = 16;
    public const int SName8 = 17;
    public const int SName9 = 18;
    public const int SInfo1 = 19;
    public const int SInfo2 = 20;
    public const int SInfo3 = 21;
    public const int SInfo4 = 22;
    public const int SInfo5 = 23;
    public const int SInfo6 = 24;
    public const int SInfo7 = 25;
    public const int SInfo8 = 26;
    public const int SInfo9 = 27;
    public const int BCall = 28;
    public const int BClear = 29;
    public const int BNext = 30;
    public const int BFinal = 31;
    public const int BNewdef = 32;
    public const int BBride = 33;
    public const int BBride2 = 34;
    public const int BQuit = 35;
    public const int BSpace = 36;
    public const int BPause = 37;
    public const int BPause2 = 38;
}
static class TStr
{
    public const int Start = 0;
    public const int Credit = 1;
    public const int Defhdr = 2;
    public const int Enehdr = 3;
    public const int Cast1 = 4;
    public const int Cast2 = 5;
    public const int Cast3 = 6;
    public const int Cast4 = 7;
    public const int Cast5 = 8;
    public const int Cast6 = 9;
    public const int Cast7 = 10;
    public const int Cast8 = 11;
    public const int Cast9 = 12;
    public const int Ene1 = 13;
    public const int Ene2 = 14;
    public const int Ene3 = 15;
    public const int Ctrl = 16;
    public const int Ctrl2 = 17;
    public const int Story = 18;
}
static class Sfx
{
    public const int Rifle = 0;
    public const int Pistol = 1;
    public const int Laser = 2;
    public const int Throw = 3;
    public const int Bash = 4;
    public const int Puff = 5;
    public const int Die = 6;
    public const int Hurt = 7;
    public const int Build = 8;
    public const int Error = 9;
    public const int Sell = 10;
    public const int Wave = 11;
    public const int Crush = 12;
    public const int Move = 13;
    public const int Lyra = 14;
    public const int Sling = 15;
    public const int Bell = 16;
}
static class Section
{
    public const int Pens = 0;
    public const int Glyphs = 1;
    public const int Images = 2;
    public const int EnemyFrames = 3;
    public const int StringsEn = 4;
    public const int StringsGr = 5;
    public const int StringData = 6;
    public const int ScoreText = 7;
    public const int SfxTable = 8;
    public const int SfxNotes = 9;
    public const int Melody = 10;
    public const int Bass = 11;
}
static class StageSection
{
    public const int Info = 0;
    public const int TileMap = 1;
    public const int CellMap = 2;
    public const int Sacks = 3;
    public const int Ground = 4;
    public const int Air = 5;
    public const int Ground2 = 6;
    public const int Waves = 7;
    public const int Tiles = 8;
    public const int StageEn = 9;
    public const int StageGr = 10;
    public const int WinEn = 11;
    public const int WinGr = 12;
    public const int LoseEn = 13;
    public const int LoseGr = 14;
}
static class Stage
{
    public const int Count = 20;
    public const int MaxTiles = 77;
}
static class TRaw
{
    public const int Hshdr = 0;
    public const int Newhs = 1;
    public const int Name = 2;
    public const int Keys = 3;
    public const int Dif0 = 4;
    public const int Dif1 = 5;
    public const int Dif2 = 6;
    public const int Dif3 = 7;
}
static class TitleSection
{
    public const int StringsEn = 0;
    public const int StringsGr = 1;
    public const int StringData = 2;
    public const int Raw = 3;
    public const int NameChars = 4;
    public const int HiScores = 5;
    public const int Art = 6;
}
