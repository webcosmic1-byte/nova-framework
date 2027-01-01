# GitHub ke language bar me "Nova" laane ke liye

GitHub repo ke language bar (kitna % kaunsi language) ka data **github/linguist** ke
`lib/linguist/languages.yml` se aata hai. Jo naam us file me nahi hai, usko GitHub
ignore karta hai — `.gitattributes` me `*.nova linguist-language=Nova` likhne se bhi
kuch nahi hota (unknown language name ignore ho jaata hai).

Isliye abhi repo me:

| Cheez | Kya karti hai |
|---|---|
| `*.nova linguist-language=Blade` | GitHub par `.nova` file **Blade ki tarah highlight** hoti hai |
| `-linguist-detectable` | `.nova` files **language stats se bahar** — bar me "Blade" nahi dikhta |

Yaani abhi bar me sirf C++ wagairah dikhega, Blade nahi. "Nova" dikhane ka ek hi
rasta hai: **Linguist me language add karwana**.

## PR kaise bhejein (github/linguist)

1. https://github.com/github/linguist fork karo.
2. `lib/linguist/languages.yml` me alphabetical jagah par `languages.yml.patch.txt`
   wali entry daalo (color apna pasand ka rakh sakte ho).
3. Naya `tm_scope` (`text.html.nova`) Linguist me register karna padta hai:
   `vendor/grammars/` me apna TextMate grammar (is repo ka
   `tools/vscode-nova/syntaxes/nova.tmLanguage.json`) submodule ki tarah jodo aur
   `grammars.yml` me scope → path mapping daalo.
4. `script/update-ids` chalao (language_id khud ban jaata hai), phir
   `bundle exec rake` se test karo.
5. PR kholo: "Add Nova language (.nova template files)".

Note: Linguist naye languages tabhi leta hai jab wo kaafi repos me use ho rahi ho
(unki policy "used in hundreds of repositories"). Isliye pehle `.nova` files ko
`-linguist-detectable` se stats se bahar rakha hai taaki galat naam na dikhe.
