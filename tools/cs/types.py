"""lcs, the C# compiler for LinCPC: the types of C# and what they are in C++.

    C#                  bits    in the C++ that lcc.py compiles
    bool                8       char
    byte, char          8       char            (a char is a character of the CPC, not UTF-16)
    sbyte               8       int             (kept in 16 bits, its sign spread out)
    short, ushort       16      int, unsigned
    int, uint           32      long, unsigned long
    float               32      float
    long, ulong, double 64      cs_Q            (eight bytes of memory, see below)
    an enum             16      int
    string              ref     char *          (a block of the heap, or a constant: csrt.cpp)
    T[]                 ref     T *             (the elements; Length is the word in front)
    a class, object     ref     Class *, Object *
    List<T>             ref     cs_List *
    StringBuilder       ref     cs_Sb *

A value of eight bytes does not fit where the C++ compiler keeps what it
works with, so such a type is "big": a variable of it is a cs_Q, and the
C++ for an expression of it is the address of where the value is (a
variable, an element, a place the function keeps for it). csnum.cpp works
on such addresses.
"""


class T:
    """A C# type."""
    def __init__(self, kind, name, bits=0, signed=False, cpp=None, elem=None, info=None, big=False, real=False):
        self.kind, self.name, self.bits, self.signed = kind, name, bits, signed
        self.cpp, self.elem, self.info = cpp, elem, info
        self.big = big                  # its value lives in memory: the C++ of an expression is its address
        self.real = real                # a number with a fraction

    def __repr__(self):
        return self.name

    # -- what kind of thing --
    def is_num(self):                   # takes part in arithmetic (char does: 'a' + 1)
        return self.kind == "prim" and self.name != "bool"

    def is_int_like(self):              # a whole number or an enum
        return (self.is_num() and not self.real) or self.kind == "enum"

    def is_small(self):                 # a whole number of at most 32 bits
        return self.is_num() and not self.real and not self.big

    def vtype(self):                    # the C++ type of an expression of this type
        return self.ctype() + " *" if self.big else self.ctype()

    def is_ref(self):
        return self.kind in ("string", "object", "class", "iface", "array", "list", "sb", "null", "typeobj", "delegate",
                             "nullable")

    def is_obj(self):                   # a reference to something with a table of virtual functions
        return self.kind in ("object", "class", "iface", "list", "sb", "delegate", "nullable")

    def is_cls(self):                   # a class or an interface of the program or of the prelude
        return self.kind in ("class", "iface")

    def is_struct(self):                # a struct: an object that is copied wherever C# copies the value
        return self.kind == "class" and self.info.struct

    # -- in C++ --
    def ctype(self):
        if self.kind == "array":
            return self.elem.ctype() + (" *" if not self.elem.ctype().endswith("*") else "*")
        if self.kind in ("class", "nullable"):
            return self.info.cname + " *"
        if self.kind == "iface":
            return "Object *"
        if self.kind == "delegate":
            return self.info.cname + " *"
        return self.cpp

    def shift(self):                    # an element of this type takes 1 << shift bytes
        if self.is_ref() or self.cpp == "int":
            return 1
        return {8: 0, 16: 1, 32: 2, 64: 3, 128: 4}[self.bits]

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
SBYTE = T("prim", "sbyte", 8, True, "int")
LONG = T("prim", "long", 64, True, "cs_Q", big=True)
ULONG = T("prim", "ulong", 64, False, "cs_Q", big=True)
FLOAT = T("prim", "float", 32, True, "float", real=True)
DOUBLE = T("prim", "double", 64, True, "cs_Q", big=True, real=True)
DECIMAL = T("prim", "decimal", 128, True, "cs_M", big=True)    # 96 bits and a scale: sixteen bytes (csdec.cpp)
STRING = T("string", "string", cpp="char *")
OBJECT = T("object", "object", cpp="Object *")
VOID = T("void", "void", cpp="void")
NULL = T("null", "null", cpp="char *")
SB = T("sb", "StringBuilder", cpp="cs_Sb *")
NEVER = T("never", "throw", cpp="int")                  # throw as an expression: it gives nothing, wherever a value is due
TYPEOBJ = T("typeobj", "Type", cpp="char *")            # x.GetType(), typeof(T): its FullName
GROUP = T("group", "method", cpp="int")                 # the name of a method, not called: it can become a delegate

PRIMS = {"bool": BOOL, "byte": BYTE, "char": CHAR, "short": SHORT, "ushort": USHORT, "int": INT, "uint": UINT,
         "sbyte": SBYTE, "long": LONG, "ulong": ULONG, "float": FLOAT, "double": DOUBLE, "decimal": DECIMAL,
         "Decimal": DECIMAL, "string": STRING, "object": OBJECT, "void": VOID,
         "Boolean": BOOL, "Byte": BYTE, "Char": CHAR, "Int16": SHORT, "UInt16": USHORT, "Int32": INT,
         "UInt32": UINT, "SByte": SBYTE, "Int64": LONG, "UInt64": ULONG, "Single": FLOAT, "Double": DOUBLE,
         "String": STRING, "Object": OBJECT, "StringBuilder": SB}

NOT_YET = {}

_arrays, _lists = {}, {}


def array_of(t):
    if id(t) not in _arrays:
        _arrays[id(t)] = T("array", t.name + "[]", elem=t)
    return _arrays[id(t)]


def list_of(t):
    if id(t) not in _lists:
        _lists[id(t)] = T("list", "List<%s>" % t.name, cpp="cs_List *", elem=t)
    return _lists[id(t)]


# the implicit numeric conversions of C#, the nearest type first
WIDENS = {"sbyte": ("short", "int", "long", "float", "double", "decimal"),
          "byte": ("short", "ushort", "int", "uint", "long", "ulong", "float", "double", "decimal"),
          "short": ("int", "long", "float", "double", "decimal"),
          "ushort": ("int", "uint", "long", "ulong", "float", "double", "decimal"),
          "int": ("long", "float", "double", "decimal"),
          "uint": ("long", "ulong", "float", "double", "decimal"),
          "long": ("float", "double", "decimal"),
          "ulong": ("float", "double", "decimal"),
          "char": ("ushort", "int", "uint", "long", "ulong", "float", "double", "decimal"),
          "float": ("double",)}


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
        self.place = code if lval else None     # what can be assigned to, as C++ (for a big type code is its address)
        self.pieces = None              # a string put together: its parts (see Gen.build)
        self.typeinfo = None            # the name of a type, not a value: what type
        self.setter = None              # a property with a set method: how to assign (a function of the value's code)
        self.rng = None                 # an int known to be in (lo, hi): see ranges.py
        self.code16 = None              # and its C++ as a 16-bit int, where it has one (code is always a long)
        self.m16 = None                 # int arithmetic: its value modulo 65536 as a 16-bit C++ int, which a
                                        # cast to short, ushort, byte or char takes instead of code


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
        self.needed = False             # called from somewhere (a method of the library is compiled only then)
        self.compiled = False
        self.binds = {}                 # a generic method made for certain types: T -> the type
        self.ext = False
        self.line = node.line if node is not None else 0

    def sig(self):
        return tuple((p.t, p.mode) for p in self.params)


class Param:
    def __init__(self, name, t, mode="in"):
        self.name, self.t, self.mode = name, t, mode
        self.cname = name
        self.default = None             # the expression for its value when a call leaves it out
        self.is_params = False          # params T[] rest
        self.is_this = False            # this T self: the method can be called as self.Method()


class GMethod:
    """A generic method as it is declared: made into a Method for each set of types it is called with."""
    def __init__(self, name, cls, node, static, cname):
        self.name, self.cls, self.node, self.static, self.cname = name, cls, node, static, cname
        self.tparams = node.tparams
        self.params = node.params
        self.ext = bool(node.params) and node.params[0].is_this
        self.instances = {}
        self.virtual = self.abstract = False
        self.kind = "method"

    def sig(self):
        return ("generic", id(self))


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
        self.lib = False                # a class of the prelude (the library that is built in)
        self.lazy = False               # of the prelude or of a library: compiled when the program names it
        self.made = False               # an object of it (or of a class that inherits from it) is made somewhere
        self.touched = False            # a field of it is read or written somewhere
        self.path = None                # the file it is in
        self.state = 0                  # 0: not looked at, 1: waiting for it, 2: its members are known
        self.t = None
        self.binds = {}                 # a generic class made for certain types: T -> the type
        self.generic = None             # and the generic class it was made from, with
        self.targs = ()                 # its type arguments
        self.gmethods = {}              # generic methods: name -> [GMethod]
        self.ginst = []                 # the methods made from them
        self.sctor = None               # static Class() { ... }
        self.indexers = []              # this[...] properties
        self.struct = False
        self.iface = False              # an interface
        self.interfaces = []            # the interfaces it names (for an interface: the ones it extends)
        self.thunks = []                # (interface method, C++ for its body here)
        self.impls = []                 # a library's class: the methods those call, compiled once an object is made
        self.localfns = []              # the functions declared inside its methods, as methods
        self.record = False
        self.positional = []            # record Point(int X, int Y): X, Y

    def all_interfaces(self):
        """The interfaces an object of this class can be seen as, inherited ones too."""
        out = []
        for c in self.chain():
            todo = list(c.interfaces)
            while todo:
                i = todo.pop(0)
                if i not in out:
                    out.append(i)
                    todo += i.interfaces
        return out

    def scopes(self):
        """Where a member of this class or interface may be declared: itself and its bases; for an
        interface, the interfaces it extends."""
        if not self.iface:
            return list(self.chain())
        return [self] + self.all_interfaces()

    def chain(self):
        """The class and its bases, the class first."""
        c = self
        while c is not None:
            yield c
            c = c.base

    def derives(self, other):
        """Is an object of this class one of other (a class or an interface) as well?"""
        if other.iface:
            return other is self or other in self.all_interfaces()
        return any(c is other for c in self.chain())

    def field(self, name):
        for c in self.chain():
            if name in c.fields:
                return c.fields[name]
        return None

    def prop(self, name):
        for c in self.scopes():
            if name in c.props:
                return c.props[name]
        return None

    def method_group(self, name):
        """All methods of that name a call can mean: those of the class first, hidden ones left out."""
        out, seen = [], set()
        for c in self.scopes():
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
