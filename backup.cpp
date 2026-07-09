#include <iostream>
#include <string>
#include <fstream>
#include <filesystem>
#include <cstdlib>

#include <nlohmann/json.hpp>
#include <yy981/env.h>
#include <yy981/time.h>
#include <yy981/string.h>


namespace fs = std::filesystem;
using json = nlohmann::json;


namespace def {
	const std::string root = "c:/backup";
}


int cmd(const std::string& str) { return std::system(str.c_str()); }

json readJson(const std::string& path) {
	std::ifstream ifs(path);
	if (!ifs) throw std::runtime_error("readJson()::ファイルを開けませんでした");
	json j;
	ifs >> j;
	return j;
}

void prepare(const json& config) {
	fs::create_directory(def::root);

	// repoごとにbackup先のbareRepoを準備
	fs::path cd = fs::current_path();
	for (const std::string& targetRepo: config.at("repos")) {
		if (!fs::exists(targetRepo)) throw std::runtime_error("対象のRepoが存在しません: " + targetRepo);
		
		// make dir
		fs::path backupPath = def::root / fs::path(targetRepo).stem();
		backupPath += ".git";
		fs::create_directories(backupPath);

		// make bare repo
		fs::current_path(backupPath);
		if (cmd("git init --bare --shared"))
			throw std::runtime_error("BareRepoの初期化に失敗しました: " + backupPath.string());
		
	}
	fs::current_path(cd);
}

void updateRepos(const json& config) {
	// pushd
	fs::path cd = fs::current_path();
	
	std::string commitMessage = "AUTO BACKUP " + getCTime("%Y/%m/%d");

	for (const std::string& repo: config.at("repos")) {
		fs::current_path(repo);
		try {	
			if (cmd("git add -A")) throw std::runtime_error("git add failed");
			if (cmd("git commit -m " + commitMessage  + " 2>null")) std::cout << "no changes to commit\n";
			// if (cmd("git gc")) throw std::runtime_error("git gc failed");
			if (cmd( std::string("git push ") + config.at("remote").get<std::string>() + " " + config.at("branch").get<std::string>()))
				throw std::runtime_error("git push failed");
			std::cout << "Backup OK\n";
		} catch (const std::runtime_error& e) {
			throw std::runtime_error("Error in repo: " + repo + " -> " + e.what());
		}
	}

	// popd
	fs::current_path(cd);
}

std::string writeFTPScript(const json& config, const json& secret, const std::string& scriptName, const std::string& cmd) {
	std::string path = scriptName + ".txt";
	std::ofstream ofs(path);
	ofs << "option confirm off\n"
		<< "open ftp://" << config.at("ftp").at("username") << ":" << secret.at("ftpPassword") << "@" << config.at("ftp").at("host") << "\n"
		<< cmd << "\n"
		<< "close\n"
		<< "exit\n";
	
	return path;
}


int main(int argc, char* argv[]) {
	// fs::path argv0 = fs::canonical(argv[0]);
	// if (!fs::exists(argv0)) {
	// 	std::cerr << "argv0 is invalid\n";
	// 	return 1;
	// }


	json config = readJson("config.json");
	json secret = readJson("secret.json");

	prepare(config);
	updateRepos(config);

	
	std::string localFile = "archive.7z";
	std::string remoteFile = config.at("ftp").at("remotePath").get<std::string>() + "archive.7z";

	// 7z
	cmd("7z a -t7z -p" + secret.at("sevenZipPassword").get<std::string>()
		 + std::string{" -mhe=on -mx=0 "} + localFile + " " + def::root);
	
	
	// push script
	std::string scriptPath = writeFTPScript(config, secret, "pull",
		"put \"" + localFile + "\" \"" + remoteFile + "\""
	);

	// run ftp
	if (
		!cmd( getEnv("localappdata") + "/programs/winscp/winscp.com /script=" + st::replace(scriptPath, "/", "\\") )
	) std::cout << "FTP Success\n"; else std::cerr << "FTP Failed\n";

	fs::remove(scriptPath);
	fs::remove(localFile);

	
}
