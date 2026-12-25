// jsonread.cs - System.Text.Json: a text looked at (JsonDocument), made and changed (JsonNode), and
// written (Utf8JsonWriter)
// long output
// pages: 60
#:property PublishAot=false
#nullable disable
using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;

string json = """
    { "name": "LinCPC", "year": 1985, "ok": true, "none": null, "off" : false,
      "sizes": [64, 128, 576, 1024 ],
      "machine": { "cpu": "Z80A", "mhz": 3.3, "roms": [ {"id": 0, "n": "BASIC"}, {"id": 7, "n": "AMSDOS"} ] },
      "text": "a \"quoted\" word,\ta tab, \\ and \/ and \u0041\u00e9", "empty": {}, "nothing": [], "big": -12345678901234,
      "e": 1.5e3 }
    """;
using (JsonDocument doc = JsonDocument.Parse(json))
{
    JsonElement root = doc.RootElement;
    Console.WriteLine($"{root.ValueKind} {root.GetProperty("name").GetString()} {root.GetProperty("year").GetInt32() + 1}");
    Console.WriteLine($"{root.GetProperty("ok").GetBoolean()} {root.GetProperty("off")} [{root.GetProperty("none")}] {root.GetProperty("none").ValueKind}");
    int sum = 0;
    foreach (JsonElement e in root.GetProperty("sizes").EnumerateArray())
        sum += e.GetInt32();
    var sizes = root.GetProperty("sizes");
    Console.WriteLine($"{sizes.GetArrayLength()} sizes, {sum} in all, the third {sizes[2]}, {sizes.EnumerateArray().Count(s => s.GetInt32() > 100)} large");
    var machine = root.GetProperty("machine");
    Console.WriteLine($"{machine.GetProperty("mhz").GetDouble() * 2} {machine.GetProperty("roms")[1].GetProperty("n")} {machine.GetProperty("roms")[0].GetRawText()}");
    Console.WriteLine(root.GetProperty("text").GetString().Length + " " + root.GetProperty("text").GetString().Substring(0, 32).Replace('\t', '_'));
    Console.WriteLine($"{root.GetProperty("big").GetInt64()} {root.GetProperty("e").GetDouble()} {root.GetProperty("e").TryGetInt32(out int none)}");
    foreach (JsonProperty p in root.EnumerateObject())
        Console.Write(p.Name + ":" + p.Value.ValueKind + " ");
    Console.WriteLine();
    Console.WriteLine($"{root.TryGetProperty("cpu", out JsonElement x)} {x.ValueKind} {root.TryGetProperty("machine", out x)} {x.ValueKind}");
    try { root.GetProperty("cpu"); } catch (KeyNotFoundException) { Console.WriteLine("no cpu here"); }
    try { root.GetProperty("name").GetInt32(); } catch (InvalidOperationException e) { Console.WriteLine(e.Message); }
    try { root.GetProperty("year").GetString(); } catch (InvalidOperationException e) { Console.WriteLine(e.Message); }
    try { root.GetProperty("year").GetByte(); } catch (FormatException e) { Console.WriteLine(e.Message); }
    try { Console.WriteLine(sizes[4]); } catch (IndexOutOfRangeException) { Console.WriteLine("four sizes only"); }
}

// ---- texts that are no JSON
string[] wrong = { "", "{", "[1,]", "{\"a\" 1}", "{\"a\":1,}", "[1 2]", "01", "1.", "tru", "\"a", "\"a\\x\"", "[1]]", "{'a':1}", "\"\t\"", "-", "1e" };
int refused = 0;
foreach (string w in wrong)
    try { JsonDocument.Parse(w); Console.WriteLine("taken: " + w); }
    catch (JsonException) { refused++; }
Console.WriteLine($"{refused} of {wrong.Length} refused");
try { JsonDocument.Parse("{\n  \"a\": 1,\n  \"b\": x\n}"); }
catch (JsonException e) { Console.WriteLine($"line {e.LineNumber}, byte {e.BytePositionInLine}"); }
Console.WriteLine(JsonDocument.Parse(" [ ] ").RootElement.GetArrayLength() + " " + JsonDocument.Parse("12").RootElement.GetInt32());

// ---- nodes
JsonNode node = JsonNode.Parse(json);
Console.WriteLine($"{node["machine"]["roms"][1]["id"]} {(int)node["year"]} {(string)node["name"]} {node["machine"]["mhz"].GetValue<double>()} {node["none"] == null}");
node["year"] = 2026;
node["sizes"].AsArray().Add(4096);
node["sizes"][0] = "small";
node["machine"].AsObject().Remove("roms");
node.AsObject().Remove("text");
Console.WriteLine(node.ToJsonString());
var made = new JsonObject { ["id"] = 5, ["tags"] = new JsonArray("a", "b", 3, null, true), ["inner"] = new JsonObject { ["x"] = 1.5 } };
made.Add("last", "end");
Console.WriteLine($"{made.Count} {made.ContainsKey("tags")} {made["tags"].AsArray().Count}");
Console.WriteLine(made.ToJsonString());
Console.WriteLine(made);
foreach (var kv in made)
    Console.Write(kv.Key + "=" + kv.Value.GetValueKind() + " ");
Console.WriteLine();
try { Console.WriteLine(made["id"]["x"]); } catch (InvalidOperationException e) { Console.WriteLine(e.Message); }
Console.WriteLine(JsonValue.Create("a<b> & 'c' + \"d\" \\ \u00e9\n").ToJsonString());

// ---- written piece by piece
var ms = new MemoryStream();
using (var w = new Utf8JsonWriter(ms, new JsonWriterOptions { Indented = true }))
{
    w.WriteStartObject();
    w.WriteString("title", "Report");
    w.WriteNumber("count", 3);
    w.WriteStartArray("items");
    for (int i = 0; i < 3; i++)
        w.WriteNumberValue(i * 0.5);
    w.WriteStringValue("x");
    w.WriteNullValue();
    w.WriteEndArray();
    w.WriteStartObject("none");
    w.WriteEndObject();
    w.WriteBoolean("done", true);
    w.WriteEndObject();
}
Console.WriteLine(Encoding.UTF8.GetString(ms.ToArray()));
