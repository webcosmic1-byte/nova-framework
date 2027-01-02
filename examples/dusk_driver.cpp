// ============================================================
//  nova::Dusk — WebDriver protocol client ka chhota example
//
//  Ye chalane ke liye ek WebDriver server chahiye:
//      chromedriver --port=9515          (Chrome)
//      geckodriver --port=9515           (Firefox, default port 4444 hota hai)
//
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_dusk_driver
//
//  Driver band ho to program "connect nahi ho paya" print karke 1 se nikalta hai.
// ============================================================

#include <nova/Dusk.hpp>

#include <iostream>
#include <string>

int main()
{
    const std::string baseUrl = "http://127.0.0.1:9515";

    nova::Dusk::WebDriver driver(baseUrl);
    driver.setHttpTimeout(30000);            // per HTTP request

    try {
        // ---- 1. session kholo (Chrome) ----
        std::cout << "Driver      : " << baseUrl << "\n";
        const std::string session = driver.startSession({{"browserName", "chrome"}});
        std::cout << "Session     : " << session << "\n";
        driver.setImplicitWait(2000);        // element dhoondhne ka wait (session ke baad hi)

        // ---- 2. page kholo ----
        driver.navigate("https://example.com/");
        std::cout << "URL         : " << driver.url() << "\n";
        std::cout << "Title       : " << driver.title() << "\n";

        // ---- 3. element dhoondho, type karo, click karo ----
        //   (example.com par form nahi hai, isliye #q na mile to "no such element"
        //    aayega — usko pakad kar aage badhte hain)
        if (driver.exists(nova::Dusk::Selector::css("input#q"))) {
            nova::Dusk::Element box = driver.element(nova::Dusk::Selector::css("input#q"));
            box.clear();
            box.type("nova dusk");
            std::cout << "Typed value : " << box.value() << "\n";

            box.hover();                      // pointer element par le jao
            box.click();                      // click
            std::cout << "Clicked     : input#q\n";
        } else {
            std::cout << "input#q nahi mila — is page par form nahi hai\n";
        }

        // ---- 4. link text se bhi dhoondh sakte ho ----
        if (driver.exists(nova::Dusk::Selector::linkText("More information..."))) {
            nova::Dusk::Element link = driver.element(nova::Dusk::Selector::linkText("More information..."));
            std::cout << "Link text   : " << link.text() << "\n";
            std::cout << "Link href   : " << link.attribute("href") << "\n";
            link.click();
            std::cout << "Clicked     : link\n";
        }

        // ---- 5. screenshot le lo ----
        driver.saveScreenshot("dusk_example_screenshot.png");
        std::cout << "Screenshot  : dusk_example_screenshot.png\n";

        // ---- 6. session band karo ----
        driver.endSession();
        std::cout << "Session     : closed\n";
    } catch (const nova::Dusk::DuskError& e) {
        std::cout << "Dusk error  : " << e.what() << "\n";
        if (!e.errorCode().empty()) std::cout << "Error code  : " << e.errorCode() << "\n";
        std::cout << "(ChromeDriver chal raha hai? -> chromedriver --port=9515)\n";
        return 1;
    }

    return 0;
}
