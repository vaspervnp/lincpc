"""lcs, the C# compiler for LinCPC: the types of C# and what they are in C++.

    C#                  bits    in the C++ that lcc.py compiles
    bool                8       char
    byte, char          8       char            (a char is a character of the CPC, not UTF-16)
    short, ushort       16      int, unsigned
    int, uint           32      long, unsigned long
    an enum             16      int
    string              ref     char *          (a block of the heap, or a constant: csrt.cpp)
    T[]                 ref     T *             (the elements; Length is the word in front)
    a class, object     ref     Class *, Object *
    List<T>             ref     cs_List *
    StringBuilder       ref     cs_Sb *
"""


class T:
    """A C# type."""
    def __init__(self, kind, name, bits=0, signed=False, cpp=None, elem=None, info=None):
        self.kind, self.name, self.bits, self.signed = kind, name, bits, signed
        self.cpp, self.elem, self.info = cpp, elem, info

    def __repr__(self):
        return self.name

    # -- what kind of thing --
    def is_num(self):                   # takes part in arithmetic (char does: 'a' + 1)
        return self.kind == "prim" and self.name != "bool"

    def is_int_like(self):              # a number or an enum
        return self.is_num() or self.kind == "enum"

    def is_ref(self):
        return self.kind in ("string", "object", "class", "array", "list", "sb", "null")

    def is_obj(self):                   # a reference to something with a table of virtual functions
        return self.kind in ("object", "class", "list", "sb")

    # -- in C++ --
    def ctype(self):
        if self.kind == "array":
            return self.elem.ctype() + (" *" if not self.elem.ctype().endswith("*") else "*")
        if self.kind == "class":
            return self.info.cname + " *"
        return self.cpp

    def shift(self):                    # an element of this type takes 1 << shift bytes
        if self.is_ref():
            return 1
        return {8: 0, 16: 1, 32: 2}[self.bits]

    def refs(self):                     # what an array of these is to the collector
        return "CS_REFS" if self.is_ref() else "CS_VALS"

    def range(self):
        if self.signed:
            return -(1 << (self.bits - 1)), (1 << (self.bits - 1)) - 1
        return 0, (1 << self.bits) - 1

    def wrap(self, v):
        """The value v as this type holds it."""
        v &= (1 << self.bits) - 1
        if self.signed and v >> (self.bits - 1):
            v -= 1 << self.bits
        return v


BOOL = T("prim", "bool", 8, False, "char")
BYTE = T("prim", "byte", 8, False, "char")
CHAR = T("prim", "char", 8, False, "char")
SHORT = T("prim", "short", 16, True, "int")
USHORT = T("prim", "ushort", 16, False, "unsigned")
INT = T("prim", "int", 32, True, "long")
UINT = T("prim", "uint", 32, False, "unsigned long")
STRING = T("string", "string", cpp="char *")
OBJECT = T("object", "object", cpp="Object *")
VOID = T("void", "void", cpp="void")
NULL = T("null", "null", cpp="char *")
SB = T("sb", "StringBuilder", cpp="cs_Sb *")

PRIMS = {"bool": BOOL, "byte": BYTE, "char": CHAR, "short": SHORT, "ushort": USHORT, "int": INT, "uint": UINT,
         "string": STRING, "object": OBJECT, "void": VOID,
         "Boolean": BOOL, "Byte": BYTE, "Char": CHAR, "Int16": SHORT, "UInt16": USHORT, "Int32": INT,
         "UInt32": UINT, "String": STRING, "Object": OBJECT, "StringBuilder": SB}

NOT_YET = {"long": "long is 64 bits, which this compiler does not have: int is 32",
           "ulong": "ulong is 64 bits, which this compiler does not have: uint is 32",
           "sbyte": "sbyte is not supported: use short",
           "float": "numbers with a fraction (float, double, decimal) are not supported yet",
           "double": "numbers with a fraction (float, double, decimal) are not supported yet",
           "decimal": "numbers with a fraction (float, double, decimal) are not supported yet",
           "Dictionary": "Dictionary is not there yet: List<T> is",
           "Stack": "Stack is not there yet: List<T> is", "Queue": "Queue is not there yet: List<T> is",
           "HashSet": "HashSet is not there yet: List<T> is"}

_arrays, _lists = {}, {}


def array_of(t):
    if id(t) not in _arrays:
        _arrays[id(t)] = T("array", t.name + "[]", elem=t)
    return _arrays[id(t)]


def list_of(t):
    if id(t) not in _lists:
        _lists[id(t)] = T("list", "List<%s>" % t.name, cpp="cs_List *", elem=t)
    return _lists[id(t)]


# implicit numeric conversions of C# (long, float and the rest left out)
WIDENS = {"byte": ("short", "ushort", "int", "uint"), "short": ("int",), "ushort": ("int", "uint"),
          "char": ("ushort", "int", "uint")}


class Val:
    """An expression that has been compiled: C++ text, its C# type, and what is known about it.

    const   its value, when the compiler knows it (a number, True/False, a str)
    lval    it can be assigned to
    pure    working it out changes nothing (it may be done in any order)
    simple  it calls nothing: a variable, a field, a constant, arithmetic on those
    """
    def __init__(self, code, t, const=None, lval=False, pure=True, simple=None):
        self.code, self.t, self.const, self.lval, self.pure = code, t, const, lval, pure
        self.simple = pure if simple is None else simple
        self.pieces = None              # a string put together: its parts (see Gen.build)
        self.typeinfo = None            # the name of a type, not a value: what type
        self.setter = None              # a property with a set method: how to assign (a function of the value's code)


class Field:
    def __init__(self, name, t, cls, static=False, const=None, init=None, line=0):
        self.name, self.t, self.cls, self.static, self.const, self.init, self.line = name, t, cls, static, const, init, line
        self.cname = None
        self.is_const = False


class Method:
    def __init__(self, name, cls, params, ret, static=False, virtual=False, abstract=False, override=False,
                 node=None, kind="method"):
        self.name, self.cls, self.params, self.ret = name, cls, params, ret
        self.static, self.virtual, self.abstract, self.override = static, virtual, abstract, override
        self.node, self.kind = node, kind
        self.cname = None
        self.body = None                # a block, or
        self.expr = None                # an expression (=> ...)
        self.chain = None               # a constructor's : base(...) or : this(...)
        self.line = node.line if node is not None else 0

    def sig(self):
        return tuple((p.t, p.mode) for p in self.params)


class Param:
    def __init__(self, name, t, mode="in"):
        self.name, self.t, self.mode = name, t, mode
        self.cname = name


class Prop:
    def __init__(self, name, t, cls, static=False):
        self.name, self.t, self.cls, self.static = name, t, cls, static
        self.field = None               # an auto-property that is just a field
        self.get = self.set = None      # or methods


class ClassInfo:
    def __init__(self, name, node, namespace=None):
        self.name, self.node, self.namespace = name, node, namespace
        self.cname = name
        self.base = None
        self.id = 0
        self.abstract = self.static = False
        self.fields, self.props, self.methods, self.ctors = {}, {}, {}, []
        self.done = False
        self.trivial = True             # new Class() needs no constructor call
        self.implicit = None            # the constructor nobody wrote, when one is needed
        self.has_tostring = False
        self.used_isa = False

    def chain(self):
        """The class and its bases, the class first."""
        c = self
        while c is not None:
            yield c
            c = c.base

    def derives(self, other):
        return any(c is other for c in self.chain())

    def field(self, name):
        for c in self.chain():
            if name in c.fields:
                return c.fields[name]
        return None

    def prop(self, name):
        for c in self.chain():
            if name in c.props:
                return c.props[name]
        return None

    def method_group(self, name):
        """All methods of that name a call can mean: those of the class first, hidden ones left out."""
        out, seen = [], set()
        for c in self.chain():
            for m in c.methods.get(name, []):
                if m.sig() not in seen:
                    seen.add(m.sig())
                    out.append(m)
        return out

    def ref_fields(self):
        """The fields of an object that are references, inherited ones too (for the collector)."""
        out = []
        for c in reversed(list(self.chain())):
            out += [f for f in c.fields.values() if not f.static and not f.is_const and f.t.is_ref()]
        return out

    def full_name(self):
        return (self.namespace + "." if self.namespace else "") + self.name


class EnumInfo:
    def __init__(self, name, node, namespace=None):
        self.name, self.node, self.namespace = name, node, namespace
        self.members = {}               # name -> value
        self.t = T("enum", name, 16, True, "int", info=self)
        self.used_names = False
