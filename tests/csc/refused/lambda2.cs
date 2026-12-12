// error: a lambda (=>) is not in this version of csc
using System;
using System.Collections.Generic;
var l = new List<int> { 3, 1 };
l.Sort((a, b) => b - a);
