// System.Text.Json.cs - a library of the SDK: JSON, under the names .NET gives it.
//
//     using System.Text.Json;                  JsonSerializer, JsonSerializerOptions, JsonNamingPolicy,
//                                              JsonDocument, JsonElement, JsonProperty, JsonValueKind,
//                                              Utf8JsonWriter, JsonException
//     using System.Text.Json.Nodes;            JsonNode, JsonObject, JsonArray, JsonValue
//     using System.Text.Json.Serialization;    [JsonPropertyName("...")], [JsonIgnore]
//
// lcs finds this file by the namespace a using line names, and compiles of it what the program uses.
//
// A text that was parsed stays a text. JsonDocument.Parse looks at all of it once (jsoncs.h); after that
// a JsonElement is the text and a place in it, 12 bytes, and what is asked of it is looked up in the text
// each time. So a document costs its text and nothing more, and a value that is wanted often is worth a
// variable. JsonNode makes an object of every value: that is for JSON that is put together or changed.
//
// JsonSerializer has no reflection to ask what a class has in it: for every type it is used with, lcs
// writes the two methods of cs_Json<T> below (tools/cs/more.py, json_class), which name its properties.
using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.Json.Nodes;
using System.Threading.Tasks;

namespace System.Text.Json
{
    static class cs_JsonC
    {
        [DllImport("jsoncs.h")] public static extern short json_ws(string s, short at);
        [DllImport("jsoncs.h")] public static extern short json_check(string s, short at);
        [DllImport("jsoncs.h")] public static extern short json_kind(string s, short at);
        [DllImport("jsoncs.h")] public static extern short json_where(string s);
        [DllImport("jsoncs.h")] public static extern short json_end(string s, short at);
        [DllImport("jsoncs.h")] public static extern short json_next(string s, short at);
        [DllImport("jsoncs.h")] public static extern short json_value(string s, short at);
        [DllImport("jsoncs.h")] public static extern short json_find(string s, short at, string name, bool any);
        [DllImport("jsoncs.h")] public static extern string json_text(string s, short at);
        [DllImport("jsoncs.h")] public static extern string json_quote(string s);
    }

    public enum JsonValueKind : byte { Undefined, Object, Array, String, Number, True, False, Null }

    public class JsonException : Exception
    {
        public long? LineNumber { get; }
        public long? BytePositionInLine { get; }

        public JsonException() : base("Exception of type 'System.Text.Json.JsonException' was thrown.") { }
        public JsonException(string message) : base(message) { }
        public JsonException(string message, Exception innerException) : base(message, innerException) { }

        // the text is wrong at `at`
        public JsonException(string text, int at) : base(Where(text, at))
        {
            LineNumber = Line(text, at);
            BytePositionInLine = at - Start(text, at);
        }

        static int Line(string text, int at)
        {
            int n = 0;
            for (int i = 0; i < at; i++)
                if (text[i] == '\n')
                    n++;
            return n;
        }

        static int Start(string text, int at)
        {
            while (at > 0 && text[at - 1] != '\n')
                at--;
            return at;
        }

        static string Where(string text, int at)
        {
            string what = at >= text.Length ? "The JSON text ends too early." : "'" + text[at] + "' is invalid here in a JSON text.";
            return what + " LineNumber: " + Line(text, at) + " | BytePositionInLine: " + (at - Start(text, at)) + ".";
        }
    }

    public class JsonDocument : IDisposable
    {
        public JsonElement RootElement { get; }

        JsonDocument(string json)
        {
            int at = cs_JsonC.json_check(json, 0);
            if (at >= 0)                        // and nothing may follow
            {
                at = cs_JsonC.json_ws(json, (short)at);
                if (at < json.Length)
                    throw new JsonException(json, at);
            }
            else
                throw new JsonException(json, cs_JsonC.json_where(json));
            RootElement = new JsonElement(json, cs_JsonC.json_ws(json, 0));
        }

        public static JsonDocument Parse(string json)
        {
            if (json == null)
                throw new ArgumentNullException("json");
            return new JsonDocument(json);
        }

        public static JsonDocument Parse(Stream utf8Json) => Parse(cs_All(utf8Json));

        public static string cs_All(Stream from)
        {
            var all = new StreamReader(from);
            return all.ReadToEnd();
        }

        public void WriteTo(Utf8JsonWriter writer) { RootElement.WriteTo(writer); }
        public void Dispose() { }
    }

    // A value in a JSON text. (A struct in .NET; here an object, which is never changed.)
    public class JsonElement
    {
        string text;
        short at;                       // where it begins; -1: there is none

        public JsonElement(string text, short at)
        {
            this.text = text;
            this.at = at;
        }

        public JsonValueKind ValueKind => (JsonValueKind)cs_JsonC.json_kind(text, at);

        void Want(JsonValueKind kind)
        {
            JsonValueKind mine = ValueKind;
            if (mine != kind)
                throw new InvalidOperationException("The requested operation requires an element of type '" + kind
                                                    + "', but the target element has type '" + mine + "'.");
        }

        // ---- objects
        public JsonElement cs_Find(string name, bool any)       // null: it has no such member
        {
            Want(JsonValueKind.Object);
            short v = cs_JsonC.json_find(text, at, name, any);
            return v < 0 ? null : new JsonElement(text, v);
        }

        public JsonElement GetProperty(string propertyName) => cs_Find(propertyName, false) ?? throw new KeyNotFoundException();

        public bool TryGetProperty(string propertyName, out JsonElement value)
        {
            value = cs_Find(propertyName, false);
            if (value != null)
                return true;
            value = new JsonElement(null, -1);
            return false;
        }

        public ObjectEnumerator EnumerateObject()
        {
            Want(JsonValueKind.Object);
            return new ObjectEnumerator(text, at);
        }

        public class ObjectEnumerator
        {
            string text;
            short at, name;

            public ObjectEnumerator(string text, short at)
            {
                this.text = text;
                this.at = at;
            }

            public ObjectEnumerator GetEnumerator() => this;

            public bool MoveNext()
            {
                name = cs_JsonC.json_next(text, at);
                if (name < 0)
                    return false;
                at = cs_JsonC.json_end(text, cs_JsonC.json_value(text, name));
                return true;
            }

            public JsonProperty Current => new JsonProperty(cs_JsonC.json_text(text, name),
                                                            new JsonElement(text, cs_JsonC.json_value(text, name)));
        }

        // ---- arrays
        public JsonElement this[int index]
        {
            get
            {
                Want(JsonValueKind.Array);
                short p = at;
                while ((p = cs_JsonC.json_next(text, p)) >= 0)
                {
                    if (index-- == 0)
                        return new JsonElement(text, p);
                    p = cs_JsonC.json_end(text, p);
                }
                throw new IndexOutOfRangeException();
            }
        }

        public int GetArrayLength()
        {
            Want(JsonValueKind.Array);
            return Count();
        }

        public int GetPropertyCount()
        {
            Want(JsonValueKind.Object);
            return Count();
        }

        int Count()
        {
            bool members = text[at] == '{';
            short p = at;
            int n = 0;
            while ((p = cs_JsonC.json_next(text, p)) >= 0)
            {
                p = cs_JsonC.json_end(text, members ? cs_JsonC.json_value(text, p) : p);
                n++;
            }
            return n;
        }

        public ArrayEnumerator EnumerateArray()
        {
            Want(JsonValueKind.Array);
            return new ArrayEnumerator(text, at);
        }

        public class ArrayEnumerator
        {
            string text;
            short at, value;

            public ArrayEnumerator(string text, short at)
            {
                this.text = text;
                this.at = at;
            }

            public ArrayEnumerator GetEnumerator() => this;

            public bool MoveNext()
            {
                value = cs_JsonC.json_next(text, at);
                if (value < 0)
                    return false;
                at = cs_JsonC.json_end(text, value);
                return true;
            }

            public JsonElement Current => new JsonElement(text, value);
        }

        // ---- values
        public string GetRawText()
        {
            if (at < 0)
                throw new InvalidOperationException();
            return text.Substring(at, cs_JsonC.json_end(text, at) - at);
        }

        public string GetString()
        {
            if (ValueKind == JsonValueKind.Null)
                return null;
            Want(JsonValueKind.String);
            return cs_JsonC.json_text(text, at);
        }

        public bool GetBoolean()
        {
            JsonValueKind kind = ValueKind;
            if (kind != JsonValueKind.True && kind != JsonValueKind.False)
                throw new InvalidOperationException("The requested operation requires an element of type 'Boolean', but the target element has type '"
                                                    + kind + "'.");
            return kind == JsonValueKind.True;
        }

        string Digits()
        {
            Want(JsonValueKind.Number);
            return GetRawText();
        }

        static void Bad() { throw new FormatException("One of the identified items was in an invalid format."); }

        public bool TryGetByte(out byte value) => byte.TryParse(Digits(), out value);
        public bool TryGetSByte(out sbyte value) => sbyte.TryParse(Digits(), out value);
        public bool TryGetInt16(out short value) => short.TryParse(Digits(), out value);
        public bool TryGetUInt16(out ushort value) => ushort.TryParse(Digits(), out value);
        public bool TryGetInt32(out int value) => int.TryParse(Digits(), out value);
        public bool TryGetUInt32(out uint value) => uint.TryParse(Digits(), out value);
        public bool TryGetInt64(out long value) => long.TryParse(Digits(), out value);
        public bool TryGetUInt64(out ulong value) => ulong.TryParse(Digits(), out value);
        public bool TryGetSingle(out float value) => float.TryParse(Digits(), out value);
        public bool TryGetDouble(out double value) => double.TryParse(Digits(), out value);
        public bool TryGetDecimal(out decimal value) => decimal.TryParse(Digits(), out value);

        public byte GetByte() { if (!TryGetByte(out var v)) Bad(); return v; }
        public sbyte GetSByte() { if (!TryGetSByte(out var v)) Bad(); return v; }
        public short GetInt16() { if (!TryGetInt16(out var v)) Bad(); return v; }
        public ushort GetUInt16() { if (!TryGetUInt16(out var v)) Bad(); return v; }
        public int GetInt32() { if (!TryGetInt32(out var v)) Bad(); return v; }
        public uint GetUInt32() { if (!TryGetUInt32(out var v)) Bad(); return v; }
        public long GetInt64() { if (!TryGetInt64(out var v)) Bad(); return v; }
        public ulong GetUInt64() { if (!TryGetUInt64(out var v)) Bad(); return v; }
        public float GetSingle() { if (!TryGetSingle(out var v)) Bad(); return v; }
        public double GetDouble() { if (!TryGetDouble(out var v)) Bad(); return v; }
        public decimal GetDecimal() { if (!TryGetDecimal(out var v)) Bad(); return v; }

        public bool ValueEquals(string text)
        {
            Want(JsonValueKind.String);
            return GetString() == text;
        }

        // what is written for it: without the white space, and strings as the writer has them
        public void cs_Put(cs_JsonOut to)
        {
            JsonValueKind kind = ValueKind;
            if (kind == JsonValueKind.Object)
            {
                to.Open('{');
                foreach (var p in EnumerateObject())
                {
                    to.Name(p.Name);
                    p.Value.cs_Put(to);
                }
                to.Close('}');
            }
            else if (kind == JsonValueKind.Array)
            {
                to.Open('[');
                foreach (var e in EnumerateArray())
                    e.cs_Put(to);
                to.Close(']');
            }
            else if (kind == JsonValueKind.String)
                to.Text(GetString());
            else
                to.Raw(GetRawText());
        }

        public void WriteTo(Utf8JsonWriter writer)
        {
            cs_Put(writer.cs_Out);
            writer.cs_Wrote();
        }

        public T Deserialize<T>(JsonSerializerOptions options = null)
            => cs_Json<T>.Read(this, options ?? JsonSerializerOptions.Default);

        public JsonElement Clone() => this;

        public override string ToString()
        {
            JsonValueKind kind = ValueKind;
            return kind == JsonValueKind.Undefined || kind == JsonValueKind.Null ? "" : kind == JsonValueKind.True ? "True"
                 : kind == JsonValueKind.False ? "False" : kind == JsonValueKind.String ? GetString() : GetRawText();
        }
    }

    public class JsonProperty
    {
        public string Name { get; }
        public JsonElement Value { get; }

        public JsonProperty(string name, JsonElement value)
        {
            Name = name;
            Value = value;
        }

        public bool NameEquals(string text) => Name == text;
        public override string ToString() => cs_JsonC.json_quote(Name) + ":" + Value.GetRawText();
    }

    // ---- writing ----

    // JSON text that is being put together: the commas, and the lines when it is to be read by people
    public class cs_JsonOut
    {
        public StringBuilder All = new StringBuilder();
        public JsonSerializerOptions Options;
        public int Depth;
        bool wide, some, named;         // some: the object or array has something in it; named: a name was the last

        public cs_JsonOut(bool wide) { this.wide = wide; }

        public cs_JsonOut(JsonSerializerOptions options)
        {
            Options = options ?? JsonSerializerOptions.Default;
            wide = Options.WriteIndented;
        }

        void Line()
        {
            All.Append('\n');
            for (int i = 0; i < Depth; i++)
                All.Append("  ");
        }

        void Next()
        {
            if (named)
            {
                named = false;
                return;
            }
            if (some)
                All.Append(',');
            if (wide && Depth > 0)
                Line();
            some = true;
        }

        public void Raw(string text)
        {
            Next();
            All.Append(text);
        }

        public void Text(string text) { Raw(text == null ? "null" : cs_JsonC.json_quote(text)); }

        public void Name(string name)
        {
            Next();
            All.Append(cs_JsonC.json_quote(name));
            All.Append(wide ? ": " : ":");
            named = true;
        }

        public void Prop(string name)           // of a class: as the options want it
        {
            JsonNamingPolicy policy = Options.PropertyNamingPolicy;
            Name(policy == null ? name : policy.ConvertName(name));
        }

        public void Open(char bracket)
        {
            Next();
            All.Append(bracket);
            Depth++;
            some = false;
        }

        public void Close(char bracket)
        {
            Depth--;
            if (wide && some)
                Line();
            All.Append(bracket);
            some = true;
        }

        public void Number(double value)
        {
            if (double.IsNaN(value) || double.IsInfinity(value))
                throw new ArgumentException(".NET number values such as positive and negative infinity cannot be written as valid JSON.");
            Raw(value.ToString());
        }

        public void Number(float value)
        {
            if (float.IsNaN(value) || float.IsInfinity(value))
                throw new ArgumentException(".NET number values such as positive and negative infinity cannot be written as valid JSON.");
            Raw(value.ToString());
        }
    }

    public class JsonWriterOptions
    {
        public bool Indented { get; set; }
    }

    // A document written piece by piece to a stream. (That a name stands where one belongs, and that all
    // brackets are closed, is left to the program.)
    public class Utf8JsonWriter : IDisposable
    {
        Stream to;
        public cs_JsonOut cs_Out;

        public Utf8JsonWriter(Stream utf8Json) : this(utf8Json, new JsonWriterOptions()) { }

        public Utf8JsonWriter(Stream utf8Json, JsonWriterOptions options)
        {
            if (utf8Json == null)
                throw new ArgumentNullException("utf8Json");
            if (!utf8Json.CanWrite)
                throw new ArgumentException("Stream was not writable.");
            to = utf8Json;
            cs_Out = new cs_JsonOut(options.Indented);
        }

        public int CurrentDepth => cs_Out.Depth;

        public void cs_Wrote()                  // (what is ready goes out in pieces: memory is short)
        {
            if (cs_Out.All.Length > 200)
                Flush();
        }

        public void Flush()
        {
            string s = cs_Out.All.ToString();
            cs_Out.All.Clear();
            if (s.Length > 0)
                to.Write(Encoding.Latin1.GetBytes(s));
        }

        public void WriteStartObject() { cs_Out.Open('{'); }
        public void WriteStartObject(string propertyName) { cs_Out.Name(propertyName); cs_Out.Open('{'); }
        public void WriteEndObject() { cs_Out.Close('}'); cs_Wrote(); }
        public void WriteStartArray() { cs_Out.Open('['); }
        public void WriteStartArray(string propertyName) { cs_Out.Name(propertyName); cs_Out.Open('['); }
        public void WriteEndArray() { cs_Out.Close(']'); cs_Wrote(); }
        public void WritePropertyName(string propertyName) { cs_Out.Name(propertyName); }

        public void WriteStringValue(string value) { cs_Out.Text(value); cs_Wrote(); }
        public void WriteBooleanValue(bool value) { cs_Out.Raw(value ? "true" : "false"); }
        public void WriteNullValue() { cs_Out.Raw("null"); }
        public void WriteNumberValue(int value) { cs_Out.Raw(value.ToString()); cs_Wrote(); }
        public void WriteNumberValue(uint value) { cs_Out.Raw(value.ToString()); cs_Wrote(); }
        public void WriteNumberValue(long value) { cs_Out.Raw(value.ToString()); cs_Wrote(); }
        public void WriteNumberValue(ulong value) { cs_Out.Raw(value.ToString()); cs_Wrote(); }
        public void WriteNumberValue(float value) { cs_Out.Number(value); cs_Wrote(); }
        public void WriteNumberValue(double value) { cs_Out.Number(value); cs_Wrote(); }
        public void WriteNumberValue(decimal value) { cs_Out.Raw(value.ToString()); cs_Wrote(); }

        public void WriteString(string propertyName, string value) { cs_Out.Name(propertyName); WriteStringValue(value); }
        public void WriteBoolean(string propertyName, bool value) { cs_Out.Name(propertyName); WriteBooleanValue(value); }
        public void WriteNull(string propertyName) { cs_Out.Name(propertyName); WriteNullValue(); }
        public void WriteNumber(string propertyName, int value) { cs_Out.Name(propertyName); WriteNumberValue(value); }
        public void WriteNumber(string propertyName, uint value) { cs_Out.Name(propertyName); WriteNumberValue(value); }
        public void WriteNumber(string propertyName, long value) { cs_Out.Name(propertyName); WriteNumberValue(value); }
        public void WriteNumber(string propertyName, ulong value) { cs_Out.Name(propertyName); WriteNumberValue(value); }
        public void WriteNumber(string propertyName, float value) { cs_Out.Name(propertyName); WriteNumberValue(value); }
        public void WriteNumber(string propertyName, double value) { cs_Out.Name(propertyName); WriteNumberValue(value); }
        public void WriteNumber(string propertyName, decimal value) { cs_Out.Name(propertyName); WriteNumberValue(value); }

        public void WriteRawValue(string json) { cs_Out.Raw(json); cs_Wrote(); }

        public void Dispose() { Flush(); }
    }

    // ---- classes from JSON, and JSON from classes ----

    public class JsonNamingPolicy
    {
        static JsonNamingPolicy camel;

        public static JsonNamingPolicy CamelCase => camel ??= new JsonNamingPolicy();

        public string ConvertName(string name)          // "Name" -> "name", "IOPort" -> "ioPort"
        {
            int n = 0;
            while (n < name.Length && char.IsUpper(name[n]) && (n == 0 || n + 1 >= name.Length || char.IsUpper(name[n + 1])))
                n++;
            return n == 0 ? name : name.Substring(0, n).ToLower() + name.Substring(n);
        }
    }

    public class JsonSerializerOptions
    {
        static JsonSerializerOptions std;

        public static JsonSerializerOptions Default => std ??= new JsonSerializerOptions();
        public static JsonSerializerOptions Web => new JsonSerializerOptions { PropertyNameCaseInsensitive = true,
                                                                              PropertyNamingPolicy = JsonNamingPolicy.CamelCase };

        public bool WriteIndented { get; set; }
        public bool PropertyNameCaseInsensitive { get; set; }
        public bool IncludeFields { get; set; }
        public JsonNamingPolicy PropertyNamingPolicy { get; set; }
    }

    // For each type T there is one, whose methods lcs writes (json_class in tools/cs/more.py):
    //     public static void Write(cs_JsonOut to, T value)
    //     public static T Read(JsonElement from, JsonSerializerOptions options)
    static class cs_Json<T>
    {
    }

    static class cs_JsonIn
    {
        public static void Bad(string type, JsonElement e)
        {
            throw new JsonException("The JSON value could not be converted to " + type + ".");
        }

        public static bool IsNull(JsonElement e) => e.ValueKind == JsonValueKind.Null;

        public static string Number(string type, JsonElement e)
        {
            if (e.ValueKind != JsonValueKind.Number)
                Bad(type, e);
            return e.GetRawText();
        }

        public static void Want(JsonValueKind kind, string type, JsonElement e)
        {
            if (e.ValueKind != kind)
                Bad(type, e);
        }

        public static bool Flag(JsonElement e)
        {
            JsonValueKind kind = e.ValueKind;
            if (kind != JsonValueKind.True && kind != JsonValueKind.False)
                Bad("System.Boolean", e);
            return kind == JsonValueKind.True;
        }

        public static string Text(string type, JsonElement e)
        {
            if (e.ValueKind != JsonValueKind.Null)
                Want(JsonValueKind.String, type, e);
            return e.GetString();
        }

        const string Zero = "\"\\u0000\"";       // (a string here holds no character 0)

        public static void PutLetter(cs_JsonOut to, char c)
        {
            to.Raw(c == '\0' ? Zero : cs_JsonC.json_quote(c.ToString()));
        }

        public static char Letter(JsonElement e)
        {
            string s = Text("System.Char", e);
            if (s == "?" && e.GetRawText() == Zero)
                return '\0';
            if (s == null || s.Length != 1)
                Bad("System.Char", e);
            return s[0];
        }

        // the member of an object that goes to the property `name`
        public static JsonElement Member(JsonElement e, string name, JsonSerializerOptions options)
            => Named(e, options.PropertyNamingPolicy == null ? name : options.PropertyNamingPolicy.ConvertName(name), options);

        public static JsonElement Named(JsonElement e, string name, JsonSerializerOptions options)
            => e.cs_Find(name, options.PropertyNameCaseInsensitive);

        // 2026-12-25 or 2026-12-25T18:30:00 (and what may follow, parts of a second and the zone, is passed over)
        public static DateTime Date(JsonElement e)
        {
            string s = Text("System.DateTime", e);
            bool good = s != null && s.Length >= 10 && s[4] == '-' && s[7] == '-';
            int hour = 0, minute = 0, second = 0;
            if (good && s.Length > 10)
                good = s.Length >= 19 && s[10] == 'T' && int.TryParse(s.Substring(11, 2), out hour)
                       && int.TryParse(s.Substring(14, 2), out minute) && int.TryParse(s.Substring(17, 2), out second);
            int year = 0, month = 0, day = 0;
            if (!good || !int.TryParse(s.Substring(0, 4), out year) || !int.TryParse(s.Substring(5, 2), out month)
                || !int.TryParse(s.Substring(8, 2), out day))
                Bad("System.DateTime", e);
            return new DateTime(year, month, day, hour, minute, second);
        }
    }

    public static class JsonSerializer
    {
        public static string Serialize<TValue>(TValue value, JsonSerializerOptions options = null)
        {
            var to = new cs_JsonOut(options);
            cs_Json<TValue>.Write(to, value);
            return to.All.ToString();
        }

        public static void Serialize<TValue>(Stream utf8Json, TValue value, JsonSerializerOptions options = null)
        {
            utf8Json.Write(SerializeToUtf8Bytes(value, options));
        }

        public static void Serialize<TValue>(Utf8JsonWriter writer, TValue value, JsonSerializerOptions options = null)
        {
            writer.cs_Out.Options = options ?? JsonSerializerOptions.Default;
            cs_Json<TValue>.Write(writer.cs_Out, value);
            writer.cs_Wrote();
        }

        public static Task SerializeAsync<TValue>(Stream utf8Json, TValue value, JsonSerializerOptions options = null)
        {
            Serialize(utf8Json, value, options);
            return Task.CompletedTask;
        }

        public static byte[] SerializeToUtf8Bytes<TValue>(TValue value, JsonSerializerOptions options = null)
            => Encoding.Latin1.GetBytes(Serialize(value, options));     // (all of it is ASCII)

        public static JsonElement SerializeToElement<TValue>(TValue value, JsonSerializerOptions options = null)
            => new JsonElement(Serialize(value, options), 0);

        public static JsonNode SerializeToNode<TValue>(TValue value, JsonSerializerOptions options = null)
            => JsonNode.cs_Of(SerializeToElement(value, options));

        public static TValue Deserialize<TValue>(string json, JsonSerializerOptions options = null)
            => cs_Json<TValue>.Read(JsonDocument.Parse(json).RootElement, options ?? JsonSerializerOptions.Default);

        public static TValue Deserialize<TValue>(Stream utf8Json, JsonSerializerOptions options = null)
            => Deserialize<TValue>(JsonDocument.cs_All(utf8Json), options);

        public static Task<TValue> DeserializeAsync<TValue>(Stream utf8Json, JsonSerializerOptions options = null)
            => Task.FromResult(Deserialize<TValue>(utf8Json, options));
    }
}

namespace System.Text.Json.Serialization
{
    // (lcs reads them where they stand; the classes are there so that their names are)
    public class JsonPropertyNameAttribute
    {
        public string Name { get; }
        public JsonPropertyNameAttribute(string name) { Name = name; }
    }

    public class JsonIgnoreAttribute { }
}

namespace System.Text.Json.Nodes
{
    // JSON as objects that can be made and changed. null stands for null, as in .NET.
    public abstract class JsonNode
    {
        public static JsonNode Parse(string json) => cs_Of(JsonDocument.Parse(json).RootElement);
        public static JsonNode Parse(Stream utf8Json) => cs_Of(JsonDocument.Parse(utf8Json).RootElement);

        public static JsonNode cs_Of(JsonElement e)
        {
            JsonValueKind kind = e.ValueKind;
            if (kind == JsonValueKind.Null)
                return null;
            if (kind == JsonValueKind.Object)
            {
                var o = new JsonObject();
                foreach (var p in e.EnumerateObject())
                    o[p.Name] = cs_Of(p.Value);
                return o;
            }
            if (kind == JsonValueKind.Array)
            {
                var a = new JsonArray();
                foreach (var x in e.EnumerateArray())
                    a.Add(cs_Of(x));
                return a;
            }
            return new JsonValue(kind == JsonValueKind.String ? cs_JsonC.json_quote(e.GetString()) : e.GetRawText());
        }

        static InvalidOperationException Not(string what)
            => new InvalidOperationException("The node must be of type '" + what + "'.");

        public virtual JsonNode this[string propertyName]
        {
            get { throw Not("JsonObject"); }
            set { throw Not("JsonObject"); }
        }

        public virtual JsonNode this[int index]
        {
            get { throw Not("JsonArray"); }
            set { throw Not("JsonArray"); }
        }

        public JsonObject AsObject() => this is JsonObject o ? o : throw Not("JsonObject");
        public JsonArray AsArray() => this is JsonArray a ? a : throw Not("JsonArray");
        public JsonValue AsValue() => this is JsonValue v ? v : throw Not("JsonValue");

        public virtual string cs_Raw() => throw Not("JsonValue");       // a value: its text
        public abstract void cs_Put(cs_JsonOut to);
        public abstract JsonValueKind GetValueKind();

        public T GetValue<T>()
        {
            string raw = cs_Raw();
            try
            {
                return cs_Json<T>.Read(new JsonElement(raw, 0), JsonSerializerOptions.Default);
            }
            catch (JsonException)
            {
                throw new InvalidOperationException("The JSON value " + raw + " cannot be converted to the type asked for.");
            }
        }

        public T Deserialize<T>(JsonSerializerOptions options = null)
            => cs_Json<T>.Read(new JsonElement(ToJsonString(), 0), options ?? JsonSerializerOptions.Default);

        public JsonNode DeepClone() => cs_Of(new JsonElement(ToJsonString(), 0));

        public string ToJsonString(JsonSerializerOptions options = null)
        {
            var to = new cs_JsonOut(options);
            cs_Put(to);
            return to.All.ToString();
        }

        public void WriteTo(Utf8JsonWriter writer, JsonSerializerOptions options = null)
        {
            cs_Put(writer.cs_Out);
            writer.cs_Wrote();
        }

        public override string ToString()       // (for people: on several lines)
        {
            var to = new cs_JsonOut(true);
            cs_Put(to);
            return to.All.ToString();
        }

        public static void cs_PutNode(cs_JsonOut to, JsonNode node)
        {
            if (node == null)
                to.Raw("null");
            else
                node.cs_Put(to);
        }

        public static implicit operator JsonNode(string value) => value == null ? null : new JsonValue(cs_JsonC.json_quote(value));
        public static implicit operator JsonNode(bool value) => new JsonValue(value ? "true" : "false");
        public static implicit operator JsonNode(int value) => new JsonValue(value.ToString());
        public static implicit operator JsonNode(long value) => new JsonValue(value.ToString());
        public static implicit operator JsonNode(double value) => JsonValue.Create(value);
        public static implicit operator JsonNode(decimal value) => new JsonValue(value.ToString());

        public static explicit operator string(JsonNode value) => value == null ? null : value.GetValue<string>();
        public static explicit operator bool(JsonNode value) => value.GetValue<bool>();
        public static explicit operator int(JsonNode value) => value.GetValue<int>();
        public static explicit operator long(JsonNode value) => value.GetValue<long>();
        public static explicit operator double(JsonNode value) => value.GetValue<double>();
        public static explicit operator decimal(JsonNode value) => value.GetValue<decimal>();
    }

    public class JsonValue : JsonNode
    {
        string raw;                     // as it is written: 12, "text", true

        public JsonValue(string raw) { this.raw = raw; }

        public static JsonValue Create<T>(T value)
        {
            string raw = JsonSerializer.Serialize(value);
            return raw == "null" ? null : new JsonValue(raw);
        }

        public bool TryGetValue<T>(out T value)
        {
            try
            {
                value = cs_Json<T>.Read(new JsonElement(raw, 0), JsonSerializerOptions.Default);
                return true;
            }
            catch (JsonException)
            {
                value = default(T);
                return false;
            }
        }

        public override string cs_Raw() => raw;
        public override void cs_Put(cs_JsonOut to) { to.Raw(raw); }
        public override JsonValueKind GetValueKind() => new JsonElement(raw, 0).ValueKind;
        public override string ToString() => raw[0] == '"' ? cs_JsonC.json_text(raw, 0) : raw;
    }

    public class JsonObject : JsonNode
    {
        List<string> names = new List<string>();
        List<JsonNode> nodes = new List<JsonNode>();

        public int Count => names.Count;

        public override JsonNode this[string propertyName]
        {
            get
            {
                int i = names.IndexOf(propertyName);
                return i < 0 ? null : nodes[i];
            }
            set
            {
                int i = names.IndexOf(propertyName);
                if (i >= 0)
                    nodes[i] = value;
                else
                {
                    names.Add(propertyName);
                    nodes.Add(value);
                }
            }
        }

        public void Add(string propertyName, JsonNode value)
        {
            if (names.Contains(propertyName))
                throw new ArgumentException("An item with the same key has already been added. Key: " + propertyName);
            names.Add(propertyName);
            nodes.Add(value);
        }

        public bool ContainsKey(string propertyName) => names.Contains(propertyName);

        public bool TryGetPropertyValue(string propertyName, out JsonNode jsonNode)
        {
            int i = names.IndexOf(propertyName);
            jsonNode = i < 0 ? null : nodes[i];
            return i >= 0;
        }

        public bool Remove(string propertyName)
        {
            int i = names.IndexOf(propertyName);
            if (i < 0)
                return false;
            names.RemoveAt(i);
            nodes.RemoveAt(i);
            return true;
        }

        public void Clear()
        {
            names.Clear();
            nodes.Clear();
        }

        public Members GetEnumerator() => new Members(names, nodes);

        public class Members
        {
            List<string> names;
            List<JsonNode> nodes;
            int at = -1;

            public Members(List<string> names, List<JsonNode> nodes)
            {
                this.names = names;
                this.nodes = nodes;
            }

            public bool MoveNext() => ++at < names.Count;
            public KeyValuePair<string, JsonNode> Current => new KeyValuePair<string, JsonNode>(names[at], nodes[at]);
        }

        public override JsonValueKind GetValueKind() => JsonValueKind.Object;

        public override void cs_Put(cs_JsonOut to)
        {
            to.Open('{');
            for (int i = 0; i < names.Count; i++)
            {
                to.Name(names[i]);
                cs_PutNode(to, nodes[i]);
            }
            to.Close('}');
        }
    }

    public class JsonArray : JsonNode
    {
        List<JsonNode> nodes = new List<JsonNode>();

        public JsonArray(params JsonNode[] items)
        {
            foreach (var n in items)
                nodes.Add(n);
        }

        public int Count => nodes.Count;

        public override JsonNode this[int index]
        {
            get { return nodes[index]; }
            set { nodes[index] = value; }
        }

        public void Add(JsonNode item) { nodes.Add(item); }
        public void Insert(int index, JsonNode item) { nodes.Insert(index, item); }
        public void RemoveAt(int index) { nodes.RemoveAt(index); }
        public void Clear() { nodes.Clear(); }

        public Items GetEnumerator() => new Items(nodes);

        public class Items
        {
            List<JsonNode> nodes;
            int at = -1;

            public Items(List<JsonNode> nodes) { this.nodes = nodes; }
            public bool MoveNext() => ++at < nodes.Count;
            public JsonNode Current => nodes[at];
        }

        public override JsonValueKind GetValueKind() => JsonValueKind.Array;

        public override void cs_Put(cs_JsonOut to)
        {
            to.Open('[');
            foreach (var n in nodes)
                cs_PutNode(to, n);
            to.Close(']');
        }
    }
}
