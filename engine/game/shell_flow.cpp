#include "game/shell_flow.h"

#include "game/game_session.h"

namespace silver::game {

std::vector<std::string> ShellFlow::startup_movies(bool with_intro) {
    std::vector<std::string> m;
    if (with_intro) {
        m.push_back("intro/info.avi");
        m.push_back("intro/intro.avi");
    }
    m.push_back("intro/silver2.smk");
    return m;
}

std::vector<ShellFlow::Request> ShellFlow::take_requests() {
    std::vector<Request> r;
    r.swap(requests_);
    return r;
}

void ShellFlow::request(Request::Kind k, int slot, const std::string& movie) {
    Request r;
    r.kind = k;
    r.slot = slot;
    r.movie = movie;
    requests_.push_back(r);
}

void ShellFlow::play_next_movie() {
    if (movies_.empty()) {
        movie_.clear();
        if (game_movie_) {
            game_movie_ = false;
            request(Request::Kind::GameMovieDone);
        }
        go(after_movies_);
        return;
    }
    movie_ = movies_.front();
    movies_.pop_front();
    go(State::Movie);
    request(Request::Kind::PlayMovie, -1, movie_);
}

void ShellFlow::start(bool with_intro) {
    in_game_ = false;
    game_movie_ = false;
    movies_.clear();
    for (const std::string& m : startup_movies(with_intro)) movies_.push_back(m);
    after_movies_ = State::MainMenu;
    play_next_movie();
}

void ShellFlow::movie_finished() {
    if (state_ == State::Movie) play_next_movie();
}

void ShellFlow::escape() {
    switch (state_) {
        case State::Movie:
            movie_finished();
            break;
        case State::Credits:
            credits_finished();
            break;
        case State::Playing:
            go(State::GameMenu);
            break;
        case State::GameMenu:
            go(State::Playing);
            break;
        default:
            back();
            break;
    }
}

void ShellFlow::back() {
    switch (state_) {
        case State::MainLoad:
        case State::MainOptions:
        case State::MainCoop:
            go(State::MainMenu);
            break;
        case State::GameSave:
            go(save_from_chronicler_ ? State::Playing : State::GameMenu);
            break;
        case State::GameLoad:
            go(load_return_);
            break;
        case State::GameOptions:
        case State::GameCoop:
            go(State::GameMenu);
            break;
        default:
            break;
    }
}

void ShellFlow::new_game() {
    if (state_ != State::MainMenu && state_ != State::MainCoop) return;
    in_game_ = true;
    request(Request::Kind::NewGame);
    go(State::Playing);
}

void ShellFlow::open_load() {
    switch (state_) {
        case State::MainMenu:
        case State::MainCoop:
            load_return_ = State::MainMenu;
            go(State::MainLoad);
            break;
        case State::GameMenu:
        case State::GameOver:
            load_return_ = state_;
            go(State::GameLoad);
            break;
        default:
            break;
    }
}

void ShellFlow::open_options() {
    if (state_ == State::MainMenu)
        go(State::MainOptions);
    else if (state_ == State::GameMenu)
        go(State::GameOptions);
}

void ShellFlow::open_coop() {
    if (state_ == State::MainMenu)
        go(State::MainCoop);
    else if (state_ == State::GameMenu)
        go(State::GameCoop);
}

void ShellFlow::join_game() {
    if (state_ != State::MainCoop) return;
    in_game_ = true;
    request(Request::Kind::JoinGame);
    go(State::Playing);
}

void ShellFlow::host_gone() {
    if (!in_game_) return;
    movies_.clear();
    movie_.clear();
    game_movie_ = false;
    in_game_ = false;
    request(Request::Kind::EndGame);
    go(State::MainCoop);
}

void ShellFlow::open_save() {
    if (state_ != State::GameMenu || !save_allowed_) return;
    save_from_chronicler_ = false;
    go(State::GameSave);
}

void ShellFlow::open_chronicler_save() {
    if (state_ != State::Playing) return;
    save_from_chronicler_ = true;
    go(State::GameSave);
}

void ShellFlow::load(int slot) {
    if (state_ != State::MainLoad && state_ != State::GameLoad) return;
    request(Request::Kind::LoadGame, slot);
    in_game_ = true;
    go(State::Playing);
}

void ShellFlow::load_failed() {
    if (load_return_ == State::MainMenu) {
        in_game_ = false;
        go(State::MainLoad);
    } else {
        go(State::GameLoad);
    }
}

void ShellFlow::saved() {
    if (state_ == State::GameSave) go(save_from_chronicler_ ? State::Playing : State::GameMenu);
}

void ShellFlow::resume() {
    if (state_ == State::GameMenu) go(State::Playing);
}

void ShellFlow::main_menu() {
    if (state_ != State::GameMenu && state_ != State::GameOver) return;
    request(Request::Kind::EndGame);
    in_game_ = false;
    go(State::MainMenu);
}

void ShellFlow::quit() {
    if (in_game_) request(Request::Kind::EndGame);
    in_game_ = false;
    request(Request::Kind::Quit);
    go(State::Quit);
}

void ShellFlow::party_defeated() {
    if (state_ == State::Playing) go(State::GameOver);
}

void ShellFlow::play_game_movie(const std::string& movie) {
    if (state_ != State::Playing) return;
    movies_.clear();
    movies_.push_back(movie);
    after_movies_ = State::Playing;
    game_movie_ = true;
    play_next_movie();
}

void ShellFlow::game_completed() {
    if (state_ != State::Playing) return;
    request(Request::Kind::EndGame);
    in_game_ = false;
    game_movie_ = false;
    movies_.clear();
    go(State::Credits);
}

void ShellFlow::credits_finished() {
    if (state_ == State::Credits) go(State::MainMenu);
}

void ShellFlow::jumped() {
    movies_.clear();
    movie_.clear();
    game_movie_ = false;
    save_from_chronicler_ = false;
    in_game_ = true;
    go(State::Playing);
}

const char* state_name(ShellFlow::State s) {
    switch (s) {
        case ShellFlow::State::Movie:
            return "Film";
        case ShellFlow::State::MainMenu:
            return "Hauptmenü";
        case ShellFlow::State::MainLoad:
            return "Laden (Hauptmenü)";
        case ShellFlow::State::MainOptions:
            return "Optionen (Hauptmenü)";
        case ShellFlow::State::Playing:
            return "Spiel";
        case ShellFlow::State::GameMenu:
            return "Spielmenü";
        case ShellFlow::State::GameSave:
            return "Speichern";
        case ShellFlow::State::GameLoad:
            return "Laden (Spiel)";
        case ShellFlow::State::GameOptions:
            return "Optionen (Spiel)";
        case ShellFlow::State::MainCoop:
            return "Koop (Hauptmenü)";
        case ShellFlow::State::GameCoop:
            return "Koop (Spiel)";
        case ShellFlow::State::GameOver:
            return "Gruppe besiegt";
        case ShellFlow::State::Credits:
            return "Abspann";
        case ShellFlow::State::Quit:
            return "Ende";
    }
    return "?";
}

bool party_defeated(const GameSession& s) {
    if (s.party().empty()) return false;
    for (const PartyMember& m : s.party()) {
        const Actor* a = s.actor(m.handle);
        if (a && !a->dead && (a->hp > 0 || a->hp_max <= 0)) return false;  // ohne Werte gilt der Held als lebend
    }
    return true;
}

}  // namespace silver::game
