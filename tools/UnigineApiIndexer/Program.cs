using System.Reflection;
using System.Runtime.Loader;
using System.Text;
using System.Text.Json;
using System.Text.Json.Serialization;
using System.Text.RegularExpressions;
using System.Xml.Linq;

namespace UnigineApiIndexer;

internal sealed class SiblingAssemblyLoadContext : AssemblyLoadContext
{
	private readonly string _baseDir;

	public SiblingAssemblyLoadContext(string primaryAssemblyPath) : base(isCollectible: true)
	{
		_baseDir = Path.GetDirectoryName(Path.GetFullPath(primaryAssemblyPath)) ?? string.Empty;
	}

	protected override Assembly? Load(AssemblyName assemblyName)
	{
		if (string.IsNullOrEmpty(assemblyName.Name) || string.IsNullOrEmpty(_baseDir))
			return null;

		string candidate = Path.Combine(_baseDir, assemblyName.Name + ".dll");
		return File.Exists(candidate) ? LoadFromAssemblyPath(candidate) : null;
	}
}

internal sealed record TypeEntry(
	[property: JsonPropertyName("id")] string Id,
	[property: JsonPropertyName("displayName")] string DisplayName,
	[property: JsonPropertyName("csharpType")] string CSharpType,
	[property: JsonPropertyName("defaultCSharpLiteral")] string DefaultCSharpLiteral,
	[property: JsonPropertyName("colorHex")] string ColorHex,
	[property: JsonPropertyName("parentTypeId")] string? ParentTypeId,
	[property: JsonPropertyName("isExec")] bool IsExec,
	[property: JsonPropertyName("isWildcard")] bool IsWildcard,
	[property: JsonPropertyName("valueEditorKind")] string? ValueEditorKind);

internal sealed record PinEntry(
	[property: JsonPropertyName("id")] string Id,
	[property: JsonPropertyName("displayName")] string DisplayName,
	[property: JsonPropertyName("direction")] string Direction,
	[property: JsonPropertyName("kind")] string Kind,
	[property: JsonPropertyName("typeId")] string TypeId,
	[property: JsonPropertyName("defaultValue")] object? DefaultValue,
	[property: JsonPropertyName("allowMultipleConnections")] bool AllowMultipleConnections,
	[property: JsonPropertyName("tooltip")] string? Tooltip);

internal sealed record BindingEntry(
	[property: JsonPropertyName("kind")] string Kind,
	[property: JsonPropertyName("templateText")] string TemplateText,
	[property: JsonPropertyName("requiredUsings")] List<string>? RequiredUsings);

internal sealed record NodeEntry(
	[property: JsonPropertyName("id")] string Id,
	[property: JsonPropertyName("title")] string Title,
	[property: JsonPropertyName("category")] string Category,
	[property: JsonPropertyName("tooltip")] string? Tooltip,
	[property: JsonPropertyName("headerColorHex")] string HeaderColorHex,
	[property: JsonPropertyName("isPure")] bool IsPure,
	[property: JsonPropertyName("isEntryPoint")] bool IsEntryPoint,
	[property: JsonPropertyName("pins")] List<PinEntry> Pins,
	[property: JsonPropertyName("binding")] BindingEntry Binding);

internal sealed class CatalogOutput
{
	[JsonPropertyName("schemaVersion")]
	public int SchemaVersion { get; set; } = 1;

	[JsonPropertyName("types")]
	public List<TypeEntry> Types { get; set; } = new();

	[JsonPropertyName("nodes")]
	public List<NodeEntry> Nodes { get; set; } = new();
}

internal static class Program
{
	private static readonly string[] CuratedEngineTypeNames =
	{
		"Node",
		"Object",
		"ObjectMeshStatic",
		"ObjectMeshDynamic",
		"ObjectMeshSkinned",
		"Light",
		"LightOmni",
		"LightProj",
		"LightWorld",
		"Camera",
		"Player",
		"PlayerSpectator",
		"PlayerPersecutor",
		"PlayerActor",
		"Body",
		"BodyRigid",
		"BodyDummy",
		"Shape",
		"ShapeBox",
		"ShapeSphere",
		"ShapeCapsule",
		"SoundSource",
		"World",
		"Physics",
		"Game",
		"Input",
		"Render",
		"Console",
		"Visualizer",
		"Material",
		"Materials"
	};

	private static readonly HashSet<string> SkippedMethodNames = new(StringComparer.Ordinal)
	{
		"Dispose", "Equals", "GetHashCode", "ToString", "GetType", "ReferenceEquals",
		"GetCPtr", "SwigRelease", "Grab", "Release", "Delete", "DeleteForce",
		"DeleteLater", "ClearPtr", "IsOwned", "HasOwnership", "GetPtr"
	};

	private static readonly Dictionary<string, string> BuiltinTypeCSharpNames = new(StringComparer.Ordinal)
	{
		["core.bool"] = "bool",
		["core.int"] = "int",
		["core.float"] = "float",
		["core.double"] = "double",
		["core.string"] = "string",
		["unigine.vec2"] = "Vec2",
		["unigine.vec3"] = "Vec3",
		["unigine.vec4"] = "Vec4",
		["unigine.fvec2"] = "vec2",
		["unigine.fvec3"] = "vec3",
		["unigine.fvec4"] = "vec4",
		["unigine.ivec2"] = "ivec2",
		["unigine.ivec3"] = "ivec3",
		["unigine.quat"] = "quat",
		["unigine.node"] = "Node",
		["unigine.object"] = "Unigine.Object",
		["unigine.component"] = "Component",
		["unigine.input_key"] = "Input.KEY"
	};

	private static int Main(string[] args)
	{
		string? assemblyPath = null;
		string? xmlPath = null;
		string? projectAssemblyPath = null;
		string? outPath = null;

		for (int i = 0; i + 1 < args.Length; i += 2)
		{
			switch (args[i])
			{
				case "--assembly":
					assemblyPath = args[i + 1];
					break;
				case "--xml":
					xmlPath = args[i + 1];
					break;
				case "--project-assembly":
					projectAssemblyPath = args[i + 1];
					break;
				case "--out":
					outPath = args[i + 1];
					break;
			}
		}

		if (string.IsNullOrWhiteSpace(assemblyPath) || string.IsNullOrWhiteSpace(outPath))
		{
			Console.Error.WriteLine("Usage: UnigineApiIndexer --assembly <UnigineSharp.dll> --out <catalog.json> [--xml <UnigineSharp.xml>] [--project-assembly <Project.dll>]");
			return 2;
		}

		if (!File.Exists(assemblyPath))
		{
			Console.Error.WriteLine($"Assembly not found: {assemblyPath}");
			return 3;
		}

		Dictionary<string, string> xmlSummaries = LoadXmlSummaries(xmlPath);

		var alc = new SiblingAssemblyLoadContext(assemblyPath);
		Assembly engineAsm = alc.LoadFromAssemblyPath(Path.GetFullPath(assemblyPath));

		Type[] allEngineTypes = GetLoadableTypes(engineAsm);
		var engineByFullName = new Dictionary<string, Type>(StringComparer.Ordinal);
		foreach (Type t in allEngineTypes)
		{
			if (t.FullName != null && !engineByFullName.ContainsKey(t.FullName))
				engineByFullName[t.FullName] = t;
		}

		var curatedSet = new HashSet<string>(CuratedEngineTypeNames, StringComparer.Ordinal);
		var curatedTypes = new List<Type>();
		foreach (string shortName in CuratedEngineTypeNames)
		{
			string fullName = "Unigine." + shortName;
			if (engineByFullName.TryGetValue(fullName, out Type? t))
				curatedTypes.Add(t);
		}

		var catalog = new CatalogOutput();
		var registeredTypeIds = new HashSet<string>(BuiltinTypeCSharpNames.Keys, StringComparer.Ordinal);
		var registeredEnumTypes = new Dictionary<string, TypeEntry>(StringComparer.Ordinal);

		string? ResolveTypeId(Type clrType, out TypeEntry? enumTypeToEmit)
		{
			enumTypeToEmit = null;
			if (clrType.IsByRef || clrType.IsPointer || clrType.IsArray || clrType.IsGenericParameter)
				return null;

			string fullName = clrType.FullName ?? clrType.Name;
			switch (fullName)
			{
				case "System.Boolean": return "core.bool";
				case "System.Int32": return "core.int";
				case "System.Single": return "core.float";
				case "System.Double": return "core.double";
				case "System.String": return "core.string";
				case "Unigine.dvec2": return "unigine.vec2";
				case "Unigine.dvec3": return "unigine.vec3";
				case "Unigine.dvec4": return "unigine.vec4";
				case "Unigine.vec2": return "unigine.fvec2";
				case "Unigine.vec3": return "unigine.fvec3";
				case "Unigine.vec4": return "unigine.fvec4";
				case "Unigine.ivec2": return "unigine.ivec2";
				case "Unigine.ivec3": return "unigine.ivec3";
				case "Unigine.quat": return "unigine.quat";
				case "Unigine.Node": return "unigine.node";
				case "Unigine.Object": return "unigine.object";
				case "Unigine.Component": return "unigine.component";
				case "Unigine.Input+KEY": return "unigine.input_key";
			}

			if (clrType.Namespace == "Unigine" && curatedSet.Contains(clrType.Name))
				return "unigine." + ToSnakeCase(clrType.Name);

			if (clrType.IsEnum && (clrType.IsPublic || clrType.IsNestedPublic))
			{
				if (fullName.StartsWith("Unigine.", StringComparison.Ordinal))
				{
					string[] names = Enum.GetNames(clrType);
					if (names.Length == 0)
						return null;

					string csType = fullName.Substring("Unigine.".Length).Replace('+', '.');
					string typeId = "unigine.enum." + ToSnakeCase(csType.Replace('.', '_'));
					if (!registeredTypeIds.Contains(typeId) && !registeredEnumTypes.ContainsKey(typeId))
					{
						enumTypeToEmit = new TypeEntry(
							Id: typeId,
							DisplayName: csType,
							CSharpType: csType,
							DefaultCSharpLiteral: $"{csType}.{names[0]}",
							ColorHex: "#84A2E8",
							ParentTypeId: null,
							IsExec: false,
							IsWildcard: false,
							ValueEditorKind: "enum");
					}
					return typeId;
				}
			}

			return null;
		}

		string GetCSharpTypeName(string typeId)
		{
			if (BuiltinTypeCSharpNames.TryGetValue(typeId, out string? name))
				return name;
			if (registeredEnumTypes.TryGetValue(typeId, out TypeEntry? enumEntry))
				return enumEntry.CSharpType;
			foreach (TypeEntry te in catalog.Types)
			{
				if (te.Id == typeId)
					return te.CSharpType;
			}
			return "object";
		}

		// 1. Register curated engine class types with BaseType parent chains
		foreach (Type t in curatedTypes)
		{
			// Skip pure static utility classes from Data pin types (still index their static members as nodes)
			if (t.IsAbstract && t.IsSealed)
				continue;

			string typeId = "unigine." + ToSnakeCase(t.Name);
			if (registeredTypeIds.Contains(typeId))
				continue;

			string? parentId = null;
			for (Type? bt = t.BaseType; bt != null; bt = bt.BaseType)
			{
				if (bt.Namespace == "Unigine" && curatedSet.Contains(bt.Name))
				{
					parentId = bt.Name switch
					{
						"Node" => "unigine.node",
						"Object" => "unigine.object",
						_ => "unigine." + ToSnakeCase(bt.Name)
					};
					break;
				}
			}

			string csType = t.Name == "Object" ? "Unigine.Object" : $"Unigine.{t.Name}";
			catalog.Types.Add(new TypeEntry(
				Id: typeId,
				DisplayName: t.Name,
				CSharpType: csType,
				DefaultCSharpLiteral: "null",
				ColorHex: "#3B9EFF",
				ParentTypeId: parentId,
				IsExec: false,
				IsWildcard: false,
				ValueEditorKind: null));
			registeredTypeIds.Add(typeId);
		}

		var emittedNodeIds = new HashSet<string>(StringComparer.Ordinal);
		var seenSignatures = new HashSet<string>(StringComparer.Ordinal);

		void IndexClassMembers(Type ownerType, string categoryPrefix, string idPrefix, bool isProjectComponent)
		{
			string className = ownerType.Name;
			string classSnake = ToSnakeCase(className);
			bool isStaticClass = ownerType.IsAbstract && ownerType.IsSealed;
			string? targetTypeId = isStaticClass ? null : (isProjectComponent ? null : ResolveTypeId(ownerType, out _));
			if (!isStaticClass && !isProjectComponent && targetTypeId == null)
				return;

			string ownerCSharpRef = ownerType.Namespace == "Unigine"
				? (ownerType.Name == "Object" ? "Unigine.Object" : ownerType.Name)
				: (ownerType.FullName?.Replace('+', '.') ?? ownerType.Name);

			string category = $"{categoryPrefix}/{className}";
			const string colorUnigine = "#7D5124";
			const string colorProject = "#2E6F5E";
			string headerColor = isProjectComponent ? colorProject : colorUnigine;

			// Index Properties
			const BindingFlags flags = BindingFlags.Public | BindingFlags.Instance | BindingFlags.Static | BindingFlags.DeclaredOnly;
			foreach (PropertyInfo prop in ownerType.GetProperties(flags).OrderBy(p => p.Name, StringComparer.Ordinal))
			{
				if (prop.GetCustomAttribute<ObsoleteAttribute>() != null)
					continue;
				if (prop.GetIndexParameters().Length > 0)
					continue;
				if (prop.Name.StartsWith("IsOwned", StringComparison.Ordinal) || prop.Name.Contains("Ptr", StringComparison.Ordinal))
					continue;

				string? propTypeId = ResolveTypeId(prop.PropertyType, out TypeEntry? enumToEmit);
				if (propTypeId == null)
					continue;
				if (enumToEmit != null && registeredEnumTypes.TryAdd(enumToEmit.Id, enumToEmit))
					catalog.Types.Add(enumToEmit);

				string? xmlDoc = LookupXmlSummary(xmlSummaries, $"P:{ownerType.FullName?.Replace('+', '.')}.{prop.Name}");

				MethodInfo? getter = prop.GetGetMethod(nonPublic: false);
				if (getter != null)
				{
					bool isStatic = getter.IsStatic;
					if (isStatic || !isProjectComponent)
					{
						string nodeId = $"{idPrefix}.{classSnake}.get_{ToSnakeCase(prop.Name)}";
						if (emittedNodeIds.Add(nodeId))
						{
							var pins = new List<PinEntry>();
							if (!isStatic)
							{
								pins.Add(MakeTargetPin(targetTypeId!, ownerType.Name == "Node"));
							}
							pins.Add(MakeDataOut("value", PrettyName(prop.Name), propTypeId));

							string expr = isStatic
								? $"{ownerCSharpRef}.{prop.Name}"
								: $"({{target}}).{prop.Name}";

							catalog.Nodes.Add(new NodeEntry(
								Id: nodeId,
								Title: $"Get {PrettyName(prop.Name)}",
								Category: category,
								Tooltip: xmlDoc,
								HeaderColorHex: headerColor,
								IsPure: true,
								IsEntryPoint: false,
								Pins: pins,
								Binding: new BindingEntry("expr", expr, null)));
						}
					}
				}

				MethodInfo? setter = prop.GetSetMethod(nonPublic: false);
				if (setter != null)
				{
					bool isStatic = setter.IsStatic;
					if (isStatic || !isProjectComponent)
					{
						string nodeId = $"{idPrefix}.{classSnake}.set_{ToSnakeCase(prop.Name)}";
						if (emittedNodeIds.Add(nodeId))
						{
							var pins = new List<PinEntry> { MakeExecIn() };
							if (!isStatic)
							{
								pins.Add(MakeTargetPin(targetTypeId!, ownerType.Name == "Node"));
							}
							pins.Add(MakeDataIn("value", PrettyName(prop.Name), propTypeId, DefaultValueForEnum(enumToEmit)));
							pins.Add(MakeExecOut());

							string stmt = isStatic
								? $"{ownerCSharpRef}.{prop.Name} = {{value}};"
								: $"({{target}}).{prop.Name} = {{value}};";

							catalog.Nodes.Add(new NodeEntry(
								Id: nodeId,
								Title: $"Set {PrettyName(prop.Name)}",
								Category: category,
								Tooltip: xmlDoc,
								HeaderColorHex: headerColor,
								IsPure: false,
								IsEntryPoint: false,
								Pins: pins,
								Binding: new BindingEntry("stmt", stmt, null)));
						}
					}
				}
			}

			// Index Methods (grouped by name, keeping up to 2 clean overloads)
			var methodGroups = ownerType.GetMethods(flags)
				.Where(m => !m.IsSpecialName && !m.IsGenericMethodDefinition && !m.ContainsGenericParameters)
				.Where(m => m.GetCustomAttribute<ObsoleteAttribute>() == null)
				.Where(m => !SkippedMethodNames.Contains(m.Name))
				.GroupBy(m => m.Name, StringComparer.Ordinal)
				.OrderBy(g => g.Key, StringComparer.Ordinal);

			foreach (var group in methodGroups)
			{
				int keptOverloads = 0;
				var ordered = group
					.OrderBy(m => m.GetParameters().Length)
					.ThenBy(m => OverloadScore(m.GetParameters()));

				foreach (MethodInfo method in ordered)
				{
					if (keptOverloads >= 2)
						break;
					if (!method.IsStatic && isProjectComponent)
						continue;

					ParameterInfo[] parameters = method.GetParameters();
					if (parameters.Length > 6)
						continue;

					string? returnTypeId = null;
					var pendingEnums = new List<TypeEntry>();
					if (method.ReturnType != typeof(void))
					{
						returnTypeId = ResolveTypeId(method.ReturnType, out TypeEntry? retEnum);
						if (returnTypeId == null)
							continue;
						if (retEnum != null)
							pendingEnums.Add(retEnum);
					}

					var mappedParams = new List<(string PinId, string DisplayName, string TypeId, object? DefaultVal)>();
					bool paramsOk = true;
					var usedPinIds = new HashSet<string>(StringComparer.Ordinal) { "exec", "target", "result" };

					foreach (ParameterInfo p in parameters)
					{
						Type paramClrType = p.ParameterType;
						if (paramClrType.IsByRef)
						{
							if (p.IsIn && !p.IsOut && paramClrType.GetElementType() is Type elemType)
								paramClrType = elemType;
							else
							{
								paramsOk = false;
								break;
							}
						}
						string? pTypeId = ResolveTypeId(paramClrType, out TypeEntry? pEnum);
						if (pTypeId == null)
						{
							paramsOk = false;
							break;
						}
						if (pEnum != null)
							pendingEnums.Add(pEnum);

						string rawName = string.IsNullOrEmpty(p.Name) ? $"arg{mappedParams.Count}" : p.Name;
						string pinId = SanitizePinId(rawName, usedPinIds);
						object? defaultVal = ExtractDefaultValue(p, pTypeId, pEnum);
						mappedParams.Add((pinId, PrettyName(rawName), pTypeId, defaultVal));
					}

					if (!paramsOk)
						continue;

					string sigKey = $"{ownerType.FullName}.{method.Name}({string.Join(",", mappedParams.Select(x => x.TypeId))})";
					if (!seenSignatures.Add(sigKey))
						continue;

					foreach (TypeEntry e in pendingEnums)
					{
						if (registeredEnumTypes.TryAdd(e.Id, e))
							catalog.Types.Add(e);
					}

					keptOverloads++;
					string baseId = $"{idPrefix}.{classSnake}.{ToSnakeCase(method.Name)}";
					string nodeId = keptOverloads == 1 ? baseId : $"{baseId}_{keptOverloads}";
					if (!emittedNodeIds.Add(nodeId))
						continue;

					string title = PrettyName(method.Name);
					if (keptOverloads > 1 && mappedParams.Count > 0)
						title += $" ({string.Join(", ", mappedParams.Select(p => p.DisplayName))})";

					bool isPure = returnTypeId != null && IsLikelyPureMethod(method.Name, mappedParams.Count);
					var pins = new List<PinEntry>();
					if (!isPure)
						pins.Add(MakeExecIn());
					if (!method.IsStatic)
						pins.Add(MakeTargetPin(targetTypeId!, ownerType.Name == "Node"));
					foreach (var mp in mappedParams)
						pins.Add(MakeDataIn(mp.PinId, mp.DisplayName, mp.TypeId, mp.DefaultVal));
					if (!isPure)
						pins.Add(MakeExecOut());
					if (returnTypeId != null)
						pins.Add(MakeDataOut("result", "Result", returnTypeId));

					string argsList = string.Join(", ", mappedParams.Select(mp => $"{{{mp.PinId}}}"));
					string callExpr = method.IsStatic
						? $"{ownerCSharpRef}.{method.Name}({argsList})"
						: $"({{target}}).{method.Name}({argsList})";

					string bindingKind;
					string templateText;
					if (isPure)
					{
						bindingKind = "expr";
						templateText = callExpr;
					}
					else if (returnTypeId == null)
					{
						bindingKind = "stmt";
						templateText = callExpr + ";";
					}
					else
					{
						bindingKind = "stmt";
						string retCSharpType = GetCSharpTypeName(returnTypeId);
						templateText = $"{retCSharpType} {{out:result}} = {callExpr};";
					}

					string? xmlDoc = LookupMethodXmlSummary(xmlSummaries, ownerType, method);
					List<string>? usings = (isProjectComponent && !string.IsNullOrEmpty(ownerType.Namespace) && ownerType.Namespace != "Unigine")
						? new List<string> { ownerType.Namespace }
						: null;

					catalog.Nodes.Add(new NodeEntry(
						Id: nodeId,
						Title: title,
						Category: category,
						Tooltip: xmlDoc,
						HeaderColorHex: headerColor,
						IsPure: isPure,
						IsEntryPoint: false,
						Pins: pins,
						Binding: new BindingEntry(bindingKind, templateText, usings)));
				}
			}
		}

		foreach (Type t in curatedTypes)
		{
			IndexClassMembers(t, "UNIGINE", "api.unigine", isProjectComponent: false);
		}

		if (!string.IsNullOrWhiteSpace(projectAssemblyPath) && File.Exists(projectAssemblyPath))
		{
			var projAlc = new SiblingAssemblyLoadContext(projectAssemblyPath);
			Assembly projAsm = projAlc.LoadFromAssemblyPath(Path.GetFullPath(projectAssemblyPath));
			foreach (Type pt in GetLoadableTypes(projAsm))
			{
				if (pt.IsPublic && !pt.IsAbstract && pt.BaseType?.FullName == "Unigine.Component")
				{
					IndexClassMembers(pt, "Project", "api.project", isProjectComponent: true);
				}
			}
		}

		Directory.CreateDirectory(Path.GetDirectoryName(Path.GetFullPath(outPath)) ?? ".");
		var jsonOpts = new JsonSerializerOptions
		{
			WriteIndented = true,
			DefaultIgnoreCondition = JsonIgnoreCondition.WhenWritingNull
		};
		File.WriteAllText(outPath, JsonSerializer.Serialize(catalog, jsonOpts), new UTF8Encoding(encoderShouldEmitUTF8Identifier: false));

		Console.WriteLine($"Indexed {catalog.Types.Count} types and {catalog.Nodes.Count} nodes -> {outPath}");
		return 0;
	}

	private static Type[] GetLoadableTypes(Assembly asm)
	{
		try
		{
			return asm.GetExportedTypes();
		}
		catch (ReflectionTypeLoadException ex)
		{
			return ex.Types.Where(t => t != null).Cast<Type>().ToArray();
		}
	}

	private static Dictionary<string, string> LoadXmlSummaries(string? xmlPath)
	{
		var map = new Dictionary<string, string>(StringComparer.Ordinal);
		if (string.IsNullOrWhiteSpace(xmlPath) || !File.Exists(xmlPath))
			return map;

		try
		{
			XDocument doc = XDocument.Load(xmlPath);
			foreach (XElement member in doc.Descendants("member"))
			{
				string? name = member.Attribute("name")?.Value;
				XElement? summary = member.Element("summary");
				if (string.IsNullOrEmpty(name) || summary == null)
					continue;
				string text = Regex.Replace(summary.Value.Trim(), @"\s+", " ");
				if (!string.IsNullOrEmpty(text))
					map[name] = text;
			}
		}
		catch
		{
			// Ignore malformed optional XML docs
		}
		return map;
	}

	private static string? LookupXmlSummary(Dictionary<string, string> map, string key)
	{
		return map.TryGetValue(key, out string? v) ? v : null;
	}

	private static string? LookupMethodXmlSummary(Dictionary<string, string> map, Type owner, MethodInfo method)
	{
		string ownerName = owner.FullName?.Replace('+', '.') ?? owner.Name;
		ParameterInfo[] ps = method.GetParameters();
		if (ps.Length == 0)
			return LookupXmlSummary(map, $"M:{ownerName}.{method.Name}");

		string paramList = string.Join(",", ps.Select(p => {
			Type pt = p.ParameterType.IsByRef && p.ParameterType.GetElementType() is Type elem ? elem : p.ParameterType;
			return (pt.FullName ?? pt.Name).Replace('+', '.');
		}));
		return LookupXmlSummary(map, $"M:{ownerName}.{method.Name}({paramList})")
			?? LookupXmlSummary(map, $"M:{ownerName}.{method.Name}");
	}

	private static int OverloadScore(ParameterInfo[] ps)
	{
		int score = 0;
		foreach (ParameterInfo p in ps)
		{
			if (p.ParameterType == typeof(float) || p.ParameterType == typeof(double))
				score += 1;
			else if (p.ParameterType.Name.Contains("vec3", StringComparison.OrdinalIgnoreCase))
				score += 0;
			else
				score += 2;
		}
		return score;
	}

	private static bool IsLikelyPureMethod(string name, int paramCount)
	{
		if (paramCount > 2)
			return false;
		if (name.Contains("Create", StringComparison.Ordinal) ||
			name.Contains("Spawn", StringComparison.Ordinal) ||
			name.Contains("Load", StringComparison.Ordinal) ||
			name.Contains("Save", StringComparison.Ordinal) ||
			name.Contains("Destroy", StringComparison.Ordinal) ||
			name.Contains("Delete", StringComparison.Ordinal) ||
			name.Contains("Add", StringComparison.Ordinal) ||
			name.Contains("Remove", StringComparison.Ordinal) ||
			name.Contains("Set", StringComparison.Ordinal) ||
			name.Contains("Play", StringComparison.Ordinal) ||
			name.Contains("Stop", StringComparison.Ordinal))
		{
			return false;
		}

		return name.StartsWith("Is", StringComparison.Ordinal) ||
			name.StartsWith("Has", StringComparison.Ordinal) ||
			name.StartsWith("Get", StringComparison.Ordinal) ||
			name.StartsWith("Find", StringComparison.Ordinal) ||
			name.StartsWith("Num", StringComparison.Ordinal) ||
			name.StartsWith("Can", StringComparison.Ordinal);
	}

	private static object? ExtractDefaultValue(ParameterInfo p, string typeId, TypeEntry? enumToEmit)
	{
		if (p.HasDefaultValue && p.DefaultValue != null && p.DefaultValue != DBNull.Value)
		{
			if (p.DefaultValue is float f && !float.IsFinite(f))
				return null;
			if (p.DefaultValue is double d && !double.IsFinite(d))
				return null;
			if (typeId is "core.bool" or "core.int" or "core.float" or "core.double" or "core.string")
				return p.DefaultValue;
			if (p.ParameterType.IsEnum)
				return p.DefaultValue.ToString();
		}
		return DefaultValueForEnum(enumToEmit);
	}

	private static object? DefaultValueForEnum(TypeEntry? enumEntry)
	{
		if (enumEntry == null)
			return null;
		int dot = enumEntry.DefaultCSharpLiteral.LastIndexOf('.');
		return dot >= 0 ? enumEntry.DefaultCSharpLiteral[(dot + 1)..] : null;
	}

	private static PinEntry MakeExecIn() =>
		new("exec", "Exec", "in", "exec", "core.exec", null, true, null);

	private static PinEntry MakeExecOut() =>
		new("exec", "Exec", "out", "exec", "core.exec", null, false, null);

	private static PinEntry MakeTargetPin(string typeId, bool defaultToSelf) =>
		new("target", "Target", "in", "data", typeId, defaultToSelf ? "__self_node" : null, false, null);

	private static PinEntry MakeDataIn(string id, string displayName, string typeId, object? defaultVal) =>
		new(id, displayName, "in", "data", typeId, defaultVal, false, null);

	private static PinEntry MakeDataOut(string id, string displayName, string typeId) =>
		new(id, displayName, "out", "data", typeId, null, true, null);

	private static string SanitizePinId(string rawName, HashSet<string> usedIds)
	{
		string cleaned = Regex.Replace(rawName, @"[^A-Za-z0-9_]", "_");
		if (string.IsNullOrEmpty(cleaned) || char.IsDigit(cleaned[0]))
			cleaned = "arg_" + cleaned;
		if (usedIds.Contains(cleaned))
			cleaned = "arg_" + cleaned;
		int suffix = 2;
		string candidate = cleaned;
		while (!usedIds.Add(candidate))
			candidate = $"{cleaned}_{suffix++}";
		return candidate;
	}

	private static string ToSnakeCase(string input)
	{
		if (string.IsNullOrEmpty(input))
			return string.Empty;
		string s = Regex.Replace(input, @"([a-z0-9])([A-Z])", "$1_$2");
		s = Regex.Replace(s, @"([A-Z]+)([A-Z][a-z])", "$1_$2");
		return s.ToLowerInvariant();
	}

	private static string PrettyName(string name)
	{
		if (string.IsNullOrEmpty(name))
			return name;
		string spaced = Regex.Replace(name, @"([a-z0-9])([A-Z])", "$1 $2");
		spaced = spaced.Replace('_', ' ').Trim();
		return char.ToUpperInvariant(spaced[0]) + spaced[1..];
	}
}
