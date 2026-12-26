using LinCPC.Web.Data;
using LinCPC.Web.Services;
using Microsoft.EntityFrameworkCore;

namespace LinCPC.Web.Api;

/// <summary>The bytes of a work for a browser: to save, a picture as PNG, a song for the player.</summary>
public static class WorkFiles
{
    public static void MapWorkFiles(this WebApplication app)
    {
        app.MapGet("/works/{id:int}/get/{name}", async (int id, string name, WorkStore store) =>
        {
            var w = await store.Seen.FirstOrDefaultAsync(x => x.Id == id && x.FileName == name);
            if (w == null)
                return Results.NotFound();
            await store.Counted(w);
            return Results.File(await store.Bytes(w), "application/octet-stream", w.FileName);
        });
        app.MapGet("/works/{id:int}/picture.png", async (int id, WorkStore store, HttpResponse r) =>
        {
            var w = await store.Seen.FirstOrDefaultAsync(x => x.Id == id && x.Kind == Kind.Picture);
            if (w == null)
                return Results.NotFound();
            r.Headers.CacheControl = "public, max-age=600";
            return Results.Bytes(Screens.Png(await store.Bytes(w)), "image/png");
        });
        app.MapGet("/works/{id:int}/song", async (int id, WorkStore store) =>
        {
            var w = await store.Seen.FirstOrDefaultAsync(x => x.Id == id && x.Kind == Kind.Music);
            return w == null ? Results.NotFound() : Results.Bytes(await store.Bytes(w), "application/octet-stream");
        });
    }
}
