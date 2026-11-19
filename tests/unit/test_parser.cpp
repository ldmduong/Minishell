#include "minishell/core/parser.h"

#include <iostream>
#include <string>
#include <vector>

int main() {
  minishell::Pipeline pipeline;
  std::string error;

  if (!minishell::Parser::parse(
          "echo \"one two\" 'three' escaped\\ word # ignored", pipeline,
          error)) {
    return 1;
  }
  if (pipeline.commands.size() != 1 ||
      pipeline.commands[0].args != std::vector<std::string>{"echo", "one two",
                                                            "three",
                                                            "escaped word"}) {
    return 2;
  }

  if (!minishell::Parser::parse("cat < input | grep x >> output &", pipeline,
                                error)) {
    return 3;
  }
  if (!pipeline.background || pipeline.commands.size() != 2 ||
      pipeline.commands[0].redirects.size() != 1 ||
      pipeline.commands[0].redirects[0].mode != minishell::RedirectMode::read ||
      pipeline.commands[0].redirects[0].path != "input" ||
      pipeline.commands[1].args != std::vector<std::string>{"grep", "x"} ||
      pipeline.commands[1].redirects.size() != 1 ||
      pipeline.commands[1].redirects[0].mode != minishell::RedirectMode::append ||
      pipeline.commands[1].redirects[0].path != "output") {
    return 4;
  }

  for (const char *invalid :
       {"| echo", "echo |", "echo || cat", "echo | | cat", "echo >", "echo > | cat",
        "echo < # missing", "&", "echo | &", "echo & other", "echo 'unfinished",
        "echo \"unfinished"}) {
    if (minishell::Parser::parse(invalid, pipeline, error) || error.empty()) {
      std::cerr << "Expected a syntax error for: " << invalid << '\n';
      return 5;
    }
  }

  if (!minishell::Parser::parse("   # comment", pipeline, error) ||
      !pipeline.commands.empty() || !error.empty()) {
    return 6;
  }

  if (!minishell::Parser::parse(
          "echo\t\"\"\t''\tpre\" two\"' post'\t\\|\t'>>'\t\"&\"\t\"\\$name\"\tword#tail",
          pipeline, error) ||
      pipeline.background || pipeline.commands.size() != 1 ||
      !pipeline.commands[0].redirects.empty() ||
      pipeline.commands[0].args !=
          std::vector<std::string>{"echo", "", "", "pre two post", "|", ">>",
                                   "&", "$name", "word#tail"}) {
    std::cerr << "Incorrect tokenization of tabs, quotes or escapes\n";
    return 7;
  }

  if (!minishell::Parser::parse(
          "cat<in.txt|grep x>>out.txt>next<\"second input\">>tail& # ignored",
          pipeline, error) ||
      !pipeline.background || pipeline.commands.size() != 2 ||
      pipeline.commands[0].args != std::vector<std::string>{"cat"} ||
      pipeline.commands[0].redirects.size() != 1 ||
      pipeline.commands[0].redirects[0].mode != minishell::RedirectMode::read ||
      pipeline.commands[0].redirects[0].path != "in.txt" ||
      pipeline.commands[1].args != std::vector<std::string>{"grep", "x"}) {
    std::cerr << "Incorrect pipeline with adjacent operators\n";
    return 8;
  }

  using minishell::RedirectMode;
  const std::vector<minishell::Redirect> expected = {
      {RedirectMode::append, "out.txt"}, {RedirectMode::write, "next"},
      {RedirectMode::read, "second input"}, {RedirectMode::append, "tail"}};
  const auto &redirects = pipeline.commands[1].redirects;
  if (redirects.size() != expected.size()) {
    std::cerr << "Missing or extra redirects\n";
    return 9;
  }
  for (size_t i = 0; i < redirects.size(); ++i) {
    if (redirects[i].mode != expected[i].mode ||
        redirects[i].path != expected[i].path) {
      std::cerr << "Incorrect redirect at index " << i << '\n';
      return 9;
    }
  }
  return 0;
}
