using Microsoft.AspNetCore.Identity;

namespace LinCPC.Web.Services;

/// <summary>What Identity has to say about a name or a password, in the reader's language.</summary>
public class Mistakes(Words t) : IdentityErrorDescriber
{
    static IdentityError E(string code, string text) => new() { Code = code, Description = text };

    public override IdentityError DefaultError() => E(nameof(DefaultError), t["That did not work. Please try again."]);
    public override IdentityError ConcurrencyFailure() => DefaultError();
    public override IdentityError InvalidToken() => E(nameof(InvalidToken), t["This link is not valid any more. Ask for a new one."]);
    public override IdentityError DuplicateUserName(string userName) => E(nameof(DuplicateUserName), t["Somebody has the name {0} already.", userName]);
    public override IdentityError InvalidUserName(string? userName) => E(nameof(InvalidUserName), t["A name has 3 to 16 letters a-z, digits, - or _."]);
    public override IdentityError PasswordTooShort(int length) => E(nameof(PasswordTooShort), t["A password has at least {0} characters.", length]);
    public override IdentityError PasswordRequiresUniqueChars(int n) => E(nameof(PasswordRequiresUniqueChars), t["A password has at least {0} different characters.", n]);
    public override IdentityError PasswordMismatch() => E(nameof(PasswordMismatch), t["That is not your password."]);
    public override IdentityError LoginAlreadyAssociated() => E(nameof(LoginAlreadyAssociated), t["That Google account belongs to another account here."]);
}
