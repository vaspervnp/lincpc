// error: a class with type parameters (generics of your own) is not in this version of csc
using System;
var b = new Box<int>();
class Box<T> { public T Value; }
