using LinCPC.Web.Data;
using LinCPC.Web.Services;
using Microsoft.AspNetCore.Mvc;
using Microsoft.AspNetCore.Mvc.RazorPages;
using Microsoft.EntityFrameworkCore;

namespace LinCPC.Web.Pages.Works;

public class ShowModel(Db db, WorkStore store, Person person) : PageModel
{
    public Work Work { get; private set; } = null!;
    public bool Mine { get; private set; }
    public string? Text { get; private set; }
    public List<Rooms.Room> Rooms { get; private set; } = [];

    public async Task<IActionResult> OnGet(int id)
    {
        var w = await db.Works.Include(x => x.User).FirstOrDefaultAsync(x => x.Id == id);
        var user = await person.User();
        Mine = w != null && user?.Id == w.UserId;
        if (w == null || (w.Hidden || w.User.Blocked) && !Mine && !await person.IsAdmin())
            return NotFound();
        Work = w;
        if (w.Kind == Kind.Source)
            Text = WorkRules.Source(await store.Bytes(w));
        if (w.Kind == Kind.Room)
            Rooms = Services.Rooms.Read(await store.Bytes(w)) ?? [];
        return Page();
    }
}
