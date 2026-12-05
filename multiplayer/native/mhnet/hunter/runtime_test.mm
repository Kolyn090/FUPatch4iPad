#include "hunter_runtime.hpp"
#include "mhnet/hunter_diagnostic.hpp"
#include "../../../mhnet/tests/test_support.hpp"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>
namespace fs=std::filesystem;
void suite(){
 char root[]="/tmp/mhnet-hunter-test.XXXXXX";CHECK(mkdtemp(root)!=nullptr);const fs::path base(root);
 mhnet_hunter::configure(false,(base/"off").c_str());mhnet_hunter::poll(1000,1,true);CHECK(!fs::exists(base/"off"));
 // Exact-target gate must refuse the macOS test executable without touching its text/data.
 mhnet_hunter::configure(true,(base/"wrong-target").c_str());mhnet_hunter::poll(1000,1,true);CHECK(!fs::exists(base/"wrong-target"));
 mhnet_hunter::test_write((base/"good").c_str(),true);CHECK(mhnet_hunter::test_wait(3000));CHECK(mhnet_hunter::test_success());
 std::size_t n=0;fs::path evidence;for(auto& p:fs::directory_iterator(base/"good")){++n;evidence=p.path();}CHECK(n==1);
 std::ifstream file(evidence);std::stringstream text;text<<file.rdbuf();CHECK(text.str().find("\"format\":\"MHNHUNT1\"")!=std::string::npos);CHECK(text.str().find("notification_sequence")!=std::string::npos);CHECK(text.str().find("name18_hex")!=std::string::npos);CHECK(text.str().find("binding_matches_store")!=std::string::npos);CHECK(text.str().find("\"complete\":true")!=std::string::npos);CHECK(fs::file_size(evidence)<2048*(mhnet::native::HunterDiagnostic::capacity+2));CHECK(text.str().find("\"records\":1024")!=std::string::npos);CHECK(text.str().find("4C.3D-notification-attribution-1")!=std::string::npos);
 struct stat st{};CHECK(stat(evidence.c_str(),&st)==0&&(st.st_mode&0777)==0600);CHECK(stat((base/"good").c_str(),&st)==0&&(st.st_mode&0777)==0700);
 fs::create_directory(base/"limit");for(unsigned i=0;i<8;++i){std::ofstream f(base/"limit"/("mhnet-hunter-"+std::to_string(i)));f<<"keep";}
 mhnet_hunter::test_write((base/"limit").c_str(),true);CHECK(mhnet_hunter::test_wait(3000));CHECK(mhnet_hunter::test_success());
 // Standing requirement: no file-count limit or archival; every existing file stays in place.
 n=0;for(auto& p:fs::directory_iterator(base/"limit")){if(p.is_regular_file())++n;}CHECK(n==9);CHECK(!fs::exists(base/"limit"/"archive"));
 {std::ofstream f(base/"not-directory");f<<"keep";}mhnet_hunter::test_write((base/"not-directory").c_str(),true);CHECK(mhnet_hunter::test_wait(3000));CHECK(!mhnet_hunter::test_success());CHECK(fs::is_regular_file(base/"not-directory"));
 CHECK(mhnet_hunter::test_late_callback());
 fs::remove_all(base);
}
int main(){return test::run("hunter_runtime",suite);}
