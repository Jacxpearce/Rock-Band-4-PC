using System.Runtime.CompilerServices;
using System.Text;

// .NET Framework has every Windows code page; .NET has them once their provider is registered. The Rock Band files'
// text (songs.dta, the packages' file names) is Windows-1252.
static class Encodings
{
  [ModuleInitializer]
  internal static void Register() => Encoding.RegisterProvider(CodePagesEncodingProvider.Instance);
}
