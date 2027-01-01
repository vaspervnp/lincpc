using System.ComponentModel.DataAnnotations;
using Microsoft.AspNetCore.Identity;
using Microsoft.EntityFrameworkCore;

namespace LinCPC.Web.Data;

/// <summary>Who has an account. UserName is what everybody sees (ASCII: an Amstrad has to write it).</summary>
public class AppUser : IdentityUser
{
    public DateTime Created { get; set; }
    public bool Blocked { get; set; }
    public bool Greek { get; set; }                 // the language of the mails to them
}

public enum Kind { Program, Picture, Music, Source, Room }

/// <summary>Something that was left here from an Amstrad. The bytes are a file of their own (WorkFiles).</summary>
public class Work
{
    public int Id { get; set; }
    public required string UserId { get; set; }
    public AppUser User { get; set; } = null!;
    public Kind Kind { get; set; }
    [MaxLength(32)] public required string FileName { get; set; }
    [MaxLength(60)] public required string Title { get; set; }
    [MaxLength(1000)] public string Description { get; set; } = "";
    public int Size { get; set; }
    [MaxLength(64)] public string Sha256 { get; set; } = "";
    public DateTime Created { get; set; }
    public DateTime Changed { get; set; }
    public int Downloads { get; set; }
    public bool Hidden { get; set; }                // taken off by an administrator
}

/// <summary>A person's best at a game: one line for each of the two.</summary>
public class Score
{
    public int Id { get; set; }
    public required string UserId { get; set; }
    public AppUser User { get; set; } = null!;
    [MaxLength(16)] public required string Game { get; set; }
    public int Points { get; set; }
    public DateTime When { get; set; }
}

/// <summary>An Amstrad that is somebody's. Its requests are signed with Key; Count never goes back.</summary>
public class Device
{
    public int Id { get; set; }
    public required string UserId { get; set; }
    public AppUser User { get; set; } = null!;
    [MaxLength(24)] public required string Name { get; set; }
    public required string Key { get; set; }        // 32 bytes, sealed by the site's data protection
    public long Count { get; set; }
    public DateTime Created { get; set; }
    public DateTime Seen { get; set; }
}

/// <summary>A code for one login on an Amstrad: valid for ten minutes, and once.</summary>
public class LoginCode
{
    public int Id { get; set; }
    public required string UserId { get; set; }
    public AppUser User { get; set; } = null!;
    [MaxLength(16)] public required string Lookup { get; set; }
    public required string Code { get; set; }       // sealed as Device.Key is
    public DateTime Expires { get; set; }
}

/// <summary>A game of chess between two of them, or one that is offered: then one side has nobody yet.</summary>
public class ChessGame
{
    public int Id { get; set; }
    public string? WhiteId { get; set; }
    public AppUser? White { get; set; }
    public string? BlackId { get; set; }
    public AppUser? Black { get; set; }
    [MaxLength(32)] public string? For { get; set; }        // offered to this one alone (the name in capitals)
    [MaxLength(8)] public required string State { get; set; }   // ChessState
    [MaxLength(1400)] public string Moves { get; set; } = "";   // " e2e4 e7e5 ..."
    public int Plies { get; set; }
    public string? DrawBy { get; set; }                     // who has offered a draw
    public int Version { get; set; }                        // one more with every change
    [MaxLength(16)] public required string WhiteKey { get; set; }   // with it one may look at the game
    [MaxLength(16)] public required string BlackKey { get; set; }
    public DateTime Created { get; set; }
    public DateTime Changed { get; set; }
}

/// <summary>Somebody says that a work should not be here.</summary>
public class Report
{
    public int Id { get; set; }
    public int WorkId { get; set; }
    public Work Work { get; set; } = null!;
    [MaxLength(500)] public required string Reason { get; set; }
    public DateTime When { get; set; }
    public bool Done { get; set; }
}
