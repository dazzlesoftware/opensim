using System.Text.Json;
using System.Text.RegularExpressions;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
var root = args[0];
var inventory = JsonDocument.Parse(File.ReadAllText(Path.Combine(root, "native-port/source-baseline.json")));
var records = new Dictionary<string, object>();
var diagnostics = new List<object>();
var conditionalLimits = new List<object>();
foreach(var item in inventory.RootElement.GetProperty("sources").EnumerateArray()) {
 var path = item.GetProperty("path").GetString()!;
 var code = File.ReadAllText(Path.Combine(root,path));
 var symbols = Regex.Matches(code, @"(?m)^\s*#(?:if|elif)\s+([^\r\n]+)")
   .SelectMany(m=>Regex.Matches(m.Groups[1].Value,@"\b[A-Za-z_]\w*\b").Select(n=>n.Value))
   .Where(s=>s!="true" && s!="false").Distinct().Order().ToArray();
 var masks = symbols.Length<=6 ? Enumerable.Range(0,1<<symbols.Length).ToArray() : new[]{0,-1};
 if(symbols.Length>6) conditionalLimits.Add(new{source=path,symbols,reason="More than 6 symbols; inspected all-off/all-on only"});
 foreach(var mask in masks) {
  var selected = symbols.Where((s,i)=>(mask & (1<<i))!=0).ToArray();
  var tree = CSharpSyntaxTree.ParseText(code,new CSharpParseOptions(LanguageVersion.Preview,preprocessorSymbols:selected),path);
  var errors=tree.GetDiagnostics().Where(d=>d.Severity==DiagnosticSeverity.Error).ToArray();
  if(errors.Length>0) diagnostics.Add(new{source=path,selected,errors=errors.Select(e=>e.ToString()).ToArray()});
  foreach(var n in tree.GetRoot().DescendantNodes()) {
   string? name = n switch {
    MethodDeclarationSyntax x=>x.Identifier.ValueText, ConstructorDeclarationSyntax x=>x.Identifier.ValueText,
    DestructorDeclarationSyntax x=>x.Identifier.ValueText, OperatorDeclarationSyntax x=>"operator "+x.OperatorToken.ValueText,
    ConversionOperatorDeclarationSyntax x=>x.ImplicitOrExplicitKeyword.ValueText+" operator "+x.Type,
    PropertyDeclarationSyntax x=>x.Identifier.ValueText, IndexerDeclarationSyntax=>"this[]",
    EventDeclarationSyntax x=>x.Identifier.ValueText,
    EventFieldDeclarationSyntax x=>string.Join(",",x.Declaration.Variables.Select(v=>v.Identifier.ValueText)), _=>null};
   if(name==null)continue;
   var line=tree.GetLineSpan(n.Span).StartLinePosition;
   var id=path+":"+n.Kind()+":"+n.SpanStart;
   var type=n.Ancestors().OfType<TypeDeclarationSyntax>().FirstOrDefault()?.Identifier.ValueText;
   var body=n switch {BaseMethodDeclarationSyntax x=>(SyntaxNode?)x.Body??x.ExpressionBody,PropertyDeclarationSyntax x=>x.AccessorList??(SyntaxNode?)x.ExpressionBody,IndexerDeclarationSyntax x=>x.AccessorList??(SyntaxNode?)x.ExpressionBody,_=>null};
   var calls=body?.DescendantNodesAndSelf().OfType<InvocationExpressionSyntax>().Select(c=>c.Expression.ToString()).Distinct().ToArray()??Array.Empty<string>();
   records[id]=new{id,source=path,line=line.Line+1,column=line.Character+1,kind=n.Kind().ToString(),name,ownerType=type,
    signature=n.ToString().Split('{')[0].Split("=>")[0].Trim(),hasBody=body!=null,
    statementKinds=body?.DescendantNodesAndSelf().OfType<StatementSyntax>().Select(s=>s.Kind().ToString()).Distinct().ToArray(),
    directCalls=calls,conditionalSymbols=selected};
  }
 }
}
var output=Path.Combine(root,"native-port/parity-audit");
File.WriteAllText(Path.Combine(output,"roslyn-method-contracts.json"),JsonSerializer.Serialize(records.Values,new JsonSerializerOptions{WriteIndented=true}));
File.WriteAllText(Path.Combine(output,"roslyn-extraction-validation.json"),JsonSerializer.Serialize(new{count=records.Count,conditionalLimits,parseDiagnosticConfigurations=diagnostics},new JsonSerializerOptions{WriteIndented=true}));
Console.WriteLine($"Extracted {records.Count} declarations. Conditional caps: {conditionalLimits.Count}. Configurations with syntax diagnostics: {diagnostics.Count}.");
