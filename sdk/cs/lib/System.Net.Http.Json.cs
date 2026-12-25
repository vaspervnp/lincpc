// System.Net.Http.Json.cs - a library of the SDK: JSON over HTTP, under the names .NET gives it.
//
//     using System.Net.Http.Json;
//
//     var p = await client.GetFromJsonAsync<Person>("http://...");
//     await client.PostAsJsonAsync("http://...", p);
//     var q = await response.Content.ReadFromJsonAsync<Person>();
//
// It is System.Net.Http.cs and System.Text.Json.cs put together. As in .NET, names in the JSON are
// written small ("name") and read whatever their capitals are, unless options say otherwise.
using System.Net.Http;
using System.Text;
using System.Text.Json;
using System.Threading.Tasks;

namespace System.Net.Http.Json
{
    public static class HttpClientJsonExtensions
    {
        public static Task<T> GetFromJsonAsync<T>(this HttpClient client, string requestUri, JsonSerializerOptions options = null)
            => Task.FromResult(JsonSerializer.Deserialize<T>(client.GetStringAsync(requestUri).Result, options ?? JsonSerializerOptions.Web));

        public static Task<HttpResponseMessage> PostAsJsonAsync<T>(this HttpClient client, string requestUri, T value, JsonSerializerOptions options = null)
            => client.PostAsync(requestUri, JsonContent.Create(value, options));

        public static Task<HttpResponseMessage> PutAsJsonAsync<T>(this HttpClient client, string requestUri, T value, JsonSerializerOptions options = null)
            => client.PutAsync(requestUri, JsonContent.Create(value, options));
    }

    public static class HttpContentJsonExtensions
    {
        public static Task<T> ReadFromJsonAsync<T>(this HttpContent content, JsonSerializerOptions options = null)
            => Task.FromResult(JsonSerializer.Deserialize<T>(content.ReadAsStringAsync().Result, options ?? JsonSerializerOptions.Web));
    }

    public static class JsonContent
    {
        public static HttpContent Create<T>(T inputValue, JsonSerializerOptions options = null)
            => new StringContent(JsonSerializer.Serialize(inputValue, options ?? JsonSerializerOptions.Web), Encoding.UTF8, "application/json");
    }
}
