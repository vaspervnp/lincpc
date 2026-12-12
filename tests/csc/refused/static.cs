// error: a static method cannot use what belongs to an object: count
using System;
class C
{
    int count;
    static void Main() { count = 1; }
}
