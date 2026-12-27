# Array (Laravel Collection jaisa)

Header: `#include <nova/Array.hpp>`

`nova::Array` ek list hai jisme har value `nova::Json` hai — number, string, object sab
ek hi list me chalte hain. Transform wale methods **naya Array** dete hain (original
waisa hi rehta hai), change wale methods in-place hote hain.

```cpp
#include <nova/Array.hpp>

nova::Array a = {3, 1, 2};
a.sortAsc();                                        // {1, 2, 3}
a.map([](const nova::Json& v) { return v.toInt() * 2; });
a.filter([](const nova::Json& v) { return v.toInt() > 1; });
a.join(", ");                                       // "1, 2, 3"
```

## Banana

`Array{}`, `Array::make({...})`, `Array::fromJson(jsonArray)`,
`Array::range(1, 5)`, `Array::range(0, 10, 2)`, `Array::repeat(value, n)`,
`Array::fill(value, n)`.

Output: `toJson()`, `toVector()`, `toString()`, `join(sep)`, `implode(sep)`.

## Size / access

`size()`, `count()`, `length()`, `isEmpty()`, `isNotEmpty()`, `get(i, default)`,
`at(i)` (throw), `first(default)`, `last(default)`, `front()`, `back()`, `has(i)`,
`operator[]`, `contains(value)`, `indexOf(value)` (-1), `lastIndexOf(value)`.

## Change (in place)

`set(i, v)`, `push(v)`, `append(v)`, `pushBack(v)`, `prepend(v)`, `pop()`, `shift()`,
`unshift(v)`, `insert(i, v)`, `remove(i)`, `removeValue(v)`, `clear()`, `resize(n, fill)`,
`swap(a, b)`, `splice(i, count)`.

## Transform (naya Array)

| Group | Methods |
|---|---|
| Loop | `map`, `mapIndexed`, `filter`, `reject`, `each`, `eachIndexed`, `reduce`, `flatMap` |
| Check | `every`, `some`, `none`, `find`, `findIndex`, `firstWhere`, `lastWhere` |
| Objects | `pluck(key)`, `where(key, value)`, `whereIn(key, values)`, `whereNotIn(key, values)`, `sortBy(key)`, `sortByDesc(key)`, `groupBy(key)` -> Json, `keyBy(key)` -> Json, `countBy(key)` -> Json |
| Sort / order | `sortAsc`, `sortDesc`, `sort`, `sortWith(less)`, `reverse`, `unique`, `uniqueBy(key)`, `rotate(steps)` |
| Slice / merge | `slice(start, len)`, `take(n)`, `skip(n)`, `chunk(size)`, `flatten`, `merge`, `concat`, `diff`, `intersect`, `unionWith`, `zip(other)`, `partition(pred)` |
| Numbers | `sum(key)`, `avg(key)`, `average(key)`, `min(key)`, `max(key)`, `median(key)` |
| Random | `random()`, `sample(count)`, `shuffle()` |

Note: `avg(key)` ka divisor poore array ka `size()` hota hai — jis item me key nahi hai
wo 0 ginti me aata hai, isliye average kam aa sakta hai. Sirf us key wale items ka
average chahiye to pehle `where`/`filter` karo.

`groupBy` / `keyBy` / `countBy` `nova::Json` (object) dete hain; baaki Array dete hain.

Example file: `examples/array_example.cpp`
