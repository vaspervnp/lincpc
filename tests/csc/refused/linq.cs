// error: no such member of System.Collections.Generic.List`1[System.Int32]: Sum
using System;
using System.Collections.Generic;
var l = new List<int> { 1, 2 };
Console.WriteLine(l.Sum());
