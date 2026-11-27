/**
 * IFJ26 Compiler — Black-Box End-to-End Pipeline Tests (Base Language Spec)
 *
 * Spawns the compiled `build/app` binary as a child process, feeds IFJ26 source
 * code to its stdin, captures stdout/stderr, and verifies exit codes and
 * IFJcode26 output headers against the base IFJ26 specification.
 */

#include <fcntl.h>
#include <gtest/gtest.h>
#include <poll.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstring>
#include <initializer_list>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#ifndef COMPILER_BIN
#define COMPILER_BIN "./build/app"
#endif

namespace {

// ============================================================================
// Child-Process Harness
// ============================================================================

struct CompilerResult {
  int exit_code = -1;
  int term_signal = 0;
  bool timed_out = false;
  std::string stdout_str;
  std::string stderr_str;
};

void SetNonBlocking(int fd) {
  int flags = fcntl(fd, F_GETFL, 0);
  if (flags != -1) {
    (void)fcntl(fd, F_SETFL, flags | O_NONBLOCK);
  }
}

void SafeClose(int& fd) {
  if (fd >= 0) {
    close(fd);
    fd = -1;
  }
}

CompilerResult RunCompiler(const std::string& source, int timeout_ms = 5000) {
  static std::once_flag sigpipe_flag;
  std::call_once(sigpipe_flag, []() { std::signal(SIGPIPE, SIG_IGN); });

  CompilerResult res;

  int in_pipe[2] = {-1, -1};
  int out_pipe[2] = {-1, -1};
  int err_pipe[2] = {-1, -1};

  if (pipe(in_pipe) != 0 || pipe(out_pipe) != 0 || pipe(err_pipe) != 0) {
    SafeClose(in_pipe[0]);
    SafeClose(in_pipe[1]);
    SafeClose(out_pipe[0]);
    SafeClose(out_pipe[1]);
    SafeClose(err_pipe[0]);
    SafeClose(err_pipe[1]);
    ADD_FAILURE() << "Failed to create pipes: " << std::strerror(errno);
    return res;
  }

  pid_t pid = fork();
  if (pid < 0) {
    SafeClose(in_pipe[0]);
    SafeClose(in_pipe[1]);
    SafeClose(out_pipe[0]);
    SafeClose(out_pipe[1]);
    SafeClose(err_pipe[0]);
    SafeClose(err_pipe[1]);
    ADD_FAILURE() << "fork() failed: " << std::strerror(errno);
    return res;
  }

  if (pid == 0) {
    // Child process: wire stdin/stdout/stderr to pipes and exec compiler binary
    dup2(in_pipe[0], STDIN_FILENO);
    dup2(out_pipe[1], STDOUT_FILENO);
    dup2(err_pipe[1], STDERR_FILENO);

    close(in_pipe[0]);
    close(in_pipe[1]);
    close(out_pipe[0]);
    close(out_pipe[1]);
    close(err_pipe[0]);
    close(err_pipe[1]);

    std::string bin_path(COMPILER_BIN);
    char* const argv[] = {bin_path.data(), nullptr};
    execv(bin_path.c_str(), argv);
    _exit(127);
  }

  // Parent process
  SafeClose(in_pipe[0]);
  SafeClose(out_pipe[1]);
  SafeClose(err_pipe[1]);

  int in_fd = in_pipe[1];
  int out_fd = out_pipe[0];
  int err_fd = err_pipe[0];

  SetNonBlocking(in_fd);
  SetNonBlocking(out_fd);
  SetNonBlocking(err_fd);

  size_t written = 0;
  if (source.empty()) {
    SafeClose(in_fd);
  }

  auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);

  auto drain_fd = [](int& fd, std::string& target) {
    char buf[4096];
    while (fd >= 0) {
      ssize_t n = read(fd, buf, sizeof(buf));
      if (n > 0) {
        target.append(buf, static_cast<size_t>(n));
      } else if (n == 0) {
        SafeClose(fd);
      } else {
        if (errno == EINTR) {
          continue;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
          break;
        }
        SafeClose(fd);
      }
    }
  };

  while (in_fd >= 0 || out_fd >= 0 || err_fd >= 0) {
    auto now = std::chrono::steady_clock::now();
    if (now >= deadline) {
      res.timed_out = true;
      kill(pid, SIGKILL);
      break;
    }

    int remaining_ms = static_cast<int>(
        std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count());
    if (remaining_ms < 1) {
      remaining_ms = 1;
    }

    std::vector<pollfd> fds;
    if (in_fd >= 0) {
      fds.push_back({in_fd, POLLOUT, 0});
    }
    if (out_fd >= 0) {
      fds.push_back({out_fd, POLLIN, 0});
    }
    if (err_fd >= 0) {
      fds.push_back({err_fd, POLLIN, 0});
    }

    int ready = poll(fds.data(), static_cast<nfds_t>(fds.size()), remaining_ms);
    if (ready < 0) {
      if (errno == EINTR) {
        continue;
      }
      break;
    }
    if (ready == 0) {
      continue;
    }

    for (const auto& pfd : fds) {
      if (pfd.fd == in_fd) {
        if (pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) {
          SafeClose(in_fd);
        } else if (pfd.revents & POLLOUT) {
          while (written < source.size()) {
            ssize_t n = write(in_fd, source.data() + written, source.size() - written);
            if (n > 0) {
              written += static_cast<size_t>(n);
            } else if (n < 0 && errno == EINTR) {
              continue;
            } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
              break;
            } else {
              // Child closed stdin early (e.g., exited on early syntax error)
              SafeClose(in_fd);
              break;
            }
          }
          if (written >= source.size()) {
            SafeClose(in_fd);
          }
        }
      } else if (pfd.fd == out_fd) {
        if (pfd.revents & (POLLIN | POLLHUP | POLLERR)) {
          drain_fd(out_fd, res.stdout_str);
        }
      } else if (pfd.fd == err_fd) {
        if (pfd.revents & (POLLIN | POLLHUP | POLLERR)) {
          drain_fd(err_fd, res.stderr_str);
        }
      }
    }
  }

  SafeClose(in_fd);
  SafeClose(out_fd);
  SafeClose(err_fd);

  // Wait for child exit while honoring remaining timeout budget
  int status = 0;
  while (true) {
    pid_t w = waitpid(pid, &status, res.timed_out ? 0 : WNOHANG);
    if (w == pid) {
      break;
    }
    if (w < 0 && errno == EINTR) {
      continue;
    }
    if (w < 0) {
      break;
    }
    if (std::chrono::steady_clock::now() >= deadline) {
      res.timed_out = true;
      kill(pid, SIGKILL);
      continue;
    }
    usleep(1000);
  }

  if (WIFEXITED(status)) {
    res.exit_code = WEXITSTATUS(status);
  } else if (WIFSIGNALED(status)) {
    res.term_signal = WTERMSIG(status);
  }

  return res;
}

bool HasValidIFJcode26Header(const std::string& output) {
  std::istringstream iss(output);
  std::string line;
  while (std::getline(iss, line)) {
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    size_t start = line.find_first_not_of(" \t");
    if (start == std::string::npos) {
      continue;
    }
    if (line[start] == '#') {
      continue;
    }
    std::string trimmed = line.substr(start);
    const std::string header = ".IFJcode26";
    if (trimmed.rfind(header, 0) != 0) {
      return false;
    }
    if (trimmed.size() == header.size()) {
      return true;
    }
    char next = trimmed[header.size()];
    return next == ' ' || next == '\t' || next == '#';
  }
  return false;
}

std::string FormatDiagnostics(const CompilerResult& res, const std::string& source) {
  std::ostringstream oss;
  oss << "\n--- Compiler Diagnostics ---\n"
      << "exit_code   : " << res.exit_code << "\n"
      << "term_signal : " << res.term_signal << "\n"
      << "timed_out   : " << (res.timed_out ? "true" : "false") << "\n"
      << "stderr      : " << res.stderr_str << "\n"
      << "stdout (first 300 chars): " << res.stdout_str.substr(0, 300) << "\n"
      << "--- Input Source ---\n"
      << source << "\n--------------------";
  return oss.str();
}

void ExpectSuccess(const std::string& source) {
  CompilerResult res = RunCompiler(source);
  ASSERT_FALSE(res.timed_out) << FormatDiagnostics(res, source);
  ASSERT_EQ(res.term_signal, 0) << "Compiler crashed with signal " << res.term_signal
                                << FormatDiagnostics(res, source);
  ASSERT_NE(res.exit_code, 127) << "Failed to execute compiler binary at: " << COMPILER_BIN;
  EXPECT_EQ(res.exit_code, 0) << FormatDiagnostics(res, source);
  EXPECT_TRUE(HasValidIFJcode26Header(res.stdout_str))
      << "Valid compilation must output IFJcode26 starting with '.IFJcode26'"
      << FormatDiagnostics(res, source);
}

void ExpectError(const std::string& source, int expected_code) {
  CompilerResult res = RunCompiler(source);
  ASSERT_FALSE(res.timed_out) << FormatDiagnostics(res, source);
  ASSERT_EQ(res.term_signal, 0) << "Compiler crashed with signal " << res.term_signal
                                << FormatDiagnostics(res, source);
  ASSERT_NE(res.exit_code, 127) << "Failed to execute compiler binary at: " << COMPILER_BIN;
  EXPECT_EQ(res.exit_code, expected_code) << FormatDiagnostics(res, source);
}

void ExpectErrorOneOf(const std::string& source, std::initializer_list<int> allowed_codes) {
  CompilerResult res = RunCompiler(source);
  ASSERT_FALSE(res.timed_out) << FormatDiagnostics(res, source);
  ASSERT_EQ(res.term_signal, 0) << "Compiler crashed with signal " << res.term_signal
                                << FormatDiagnostics(res, source);
  ASSERT_NE(res.exit_code, 127) << "Failed to execute compiler binary at: " << COMPILER_BIN;

  bool matched = false;
  for (int code : allowed_codes) {
    if (res.exit_code == code) {
      matched = true;
      break;
    }
  }
  EXPECT_TRUE(matched) << "Unexpected exit code " << res.exit_code
                       << FormatDiagnostics(res, source);
}

// ============================================================================
// 1. VALID BASE LANGUAGE PROGRAMS (Expected Exit Code: 0)
// ============================================================================

TEST(E2EValidTest, MinimalProgram) {
  ExpectSuccess(R"IFJ(import ifj26.*
@main def main(): Unit = ()
)IFJ");
}

TEST(E2EValidTest, MinimalProgramNoTrailingNewline) {
  ExpectSuccess("import ifj26.*\n@main def run(): Unit = ()");
}

TEST(E2EValidTest, PrologWithPrecedingCommentsAndWhitespace) {
  ExpectSuccess(R"IFJ(

  // line comment before prolog
/* block comment
   /* nested block comment */
   before prolog */
import   ifj26.*

@main
def entryPoint(): Unit =
  ()
)IFJ");
}

TEST(E2EValidTest, MainWithInferredUnitReturnType) {
  ExpectSuccess(R"IFJ(import ifj26.*

@main def start() =
  print("ok")
)IFJ");
}

TEST(E2EValidTest, MainBeforeAndAfterHelpers) {
  ExpectSuccess(R"IFJ(import ifj26.*

def first(): Int = 1

@main def run(): Unit =
  val a = first()
  val b = second(a)
  print(b)

def second(x: Int): Int = x + 2
)IFJ");
}

TEST(E2EValidTest, AllNumericLiterals) {
  ExpectSuccess(R"IFJ(import ifj26.*

@main def main(): Unit =
  val i0: Int = 0
  val i1: Int = 42
  val i2: Int = 1_000_000
  val i3: Int = -42
  val d0: Double = 0.0
  val d1: Double = 3.14159
  val d2: Double = .5
  val d3: Double = 1e5
  val d4: Double = 1E-5
  val d5: Double = 2.5e+3
  val d6: Double = 1_0.2_5e1_0
  val d7: Double = 1.0d
  val d8: Double = 2.5D
  val d9: Double = .25e2D
  val d10: Double = -3.5
  print(i0)
  print(i1)
  print(i2)
  print(i3)
  print(d0)
  print(d1)
  print(d2)
  print(d3)
  print(d4)
  print(d5)
  print(d6)
  print(d7)
  print(d8)
  print(d9)
  print(d10)
)IFJ");
}

TEST(E2EValidTest, StringLiteralsAndEscapes) {
  ExpectSuccess(R"IFJ(import ifj26.*

@main def main(): Unit =
  val empty: String = ""
  val escaped: String = "quote:\" slash:\\ nl:\n cr:\r tab:\t hash:#"
  val multi: String = """line one
line two with \n literal and "quotes"
line three"""
  val concat = empty + escaped + multi
  print(concat)
)IFJ");
}

TEST(E2EValidTest, UnitTypeAsVariableParamAndEquality) {
  ExpectSuccess(R"IFJ(import ifj26.*

def takeUnit(u: Unit): Unit =
  val copy: Unit = u
  if copy == () then
    print(copy)
  else
    ()

@main def main(): Unit =
  val u: Unit = ()
  val s = toStr(u)
  print(s)
  takeUnit(u)
)IFJ");
}

TEST(E2EValidTest, ImplicitIntToDoubleConversion) {
  ExpectSuccess(R"IFJ(import ifj26.*

def acceptDouble(x: Double): Double =
  return 42

def singleLinePromote(): Double = 7

@main def main(): Unit =
  val a: Double = 10
  var b: Double = 1.5
  b = 20
  val c: Double = 1 + 2.5
  val d: Double = 2.5 - 1
  val e: Double = 3 * 1.5
  val f: Double = 5 / 2.0
  val g: Double = 5.0 / 2
  val h = acceptDouble(5)
  val i = singleLinePromote()
  val j = toInt(5)
  if 1 < 1.5 then
    if 2 == 2.0 then
      if 3 != 3.5 then
        print(a + b + c + d + e + f + g + h + i)
        print(j)
      else
        ()
    else
      ()
  else
    ()
)IFJ");
}

TEST(E2EValidTest, ExpressionsPrecedenceAndComparisons) {
  ExpectSuccess(R"IFJ(import ifj26.*

@main def main(): Unit =
  val a = 1 + 2 * 3 - 4 / 2
  val b = (1 + 2) * (3 - 4) / 2
  val c = -a + (-b)
  val d = -(-c)
  if "abc" < "abd" then
    if "b" >= "a" then
      if "x" != "y" then
        print(d)
      else
        ()
    else
      ()
  else
    ()
)IFJ");
}

TEST(E2EValidTest, ScopingAndShadowing) {
  ExpectSuccess(R"IFJ(import ifj26.*

@main def main(): Unit =
  val x: Int = 10
  var y: Int = 1
  if x > 5 then
    var x: String = "shadowed val as var with different type"
    x = x + "!"
    val y: Double = 3.14
    print(x)
    print(y)
  else
    val x: Double = 2.5
    val sibling = 99
    print(x)
    print(sibling)

  while y < 3 do
    val x: String = "loop shadow"
    print(x)
    y = y + 1

  // Outer x must still be Int here
  val check: Int = x + y
  print(check)
)IFJ");
}

TEST(E2EValidTest, MutualRecursionWithExplicitReturnTypes) {
  ExpectSuccess(R"IFJ(import ifj26.*

def isEven(n: Int): Int =
  if n == 0 then
    return 1
  else
    val prev = n - 1
    return isOdd(prev)

def isOdd(n: Int): Int =
  if n == 0 then
    return 0
  else
    val prev = n - 1
    return isEven(prev)

@main def main(): Unit =
  val res = isEven(6)
  print(res)
)IFJ");
}

TEST(E2EValidTest, FunctionReturnRulesAndUnitDiscarding) {
  ExpectSuccess(R"IFJ(import ifj26.*

// Single-line inferred return type
def square(x: Int) = x * x

// Multi-line inferred Int from last expression
def addOne(x: Int) =
  val y = x + 1
  y

// Multi-line inferred Unit when ending with assignment/val/while
def endsWithAssign(x: Int) =
  var a = x
  a = a + 1

def endsWithWhile(n: Int) =
  var i = 0
  while i < n do
    i = i + 1

// Explicit Unit discards returned/last expression value
def discardLastExpr(): Unit =
  val x = 5
  x + 10

def discardReturnExpr(): Unit =
  return 42

def bareReturnInUnit(n: Int): Unit =
  if n < 0 then
    return
  else
    print(n)

// Non-Unit function ending with nested if/else where all branches return
def classify(n: Int): Int =
  if n < 0 then
    return -1
  else
    if n == 0 then
      return 0
    else
      return 1

// Inferred Unit function ending with if/else whose branches evaluate to Unit
def inferredUnitIf(n: Int) =
  if n > 0 then
    print(n)
  else
    val tmp = 0

@main def main(): Unit =
  val a = square(4)
  val b = addOne(a)
  endsWithAssign(b)
  endsWithWhile(3)
  discardLastExpr()
  discardReturnExpr()
  bareReturnInUnit(b)
  val c = classify(b)
  inferredUnitIf(c)
)IFJ");
}

TEST(E2EValidTest, SemicolonsMultilineParensTrailingCommasAndComments) {
  ExpectSuccess(R"IFJ(import ifj26.*

def sumThree(
  a: Int,
  b: Int,
  c: Int,
): Int =
  val x = (
    a +
      b +
      c
  )
  x

@main def main(): Unit =
  val/*inline comment*/a = 1; val b = 2; var c = 3
  /* multiline block
     comment acts as EOL */
  c = sumThree(
    a,
    b,
    c,
  )
  // comment with weird indentation inside block
    // another comment

  print(c)
)IFJ");
}

TEST(E2EValidTest, AllBaseBuiltinFunctions) {
  ExpectSuccess(R"IFJ(import ifj26.*

@main def main(): Unit =
  val line: String = readLine()
  val iv: Int = readInt()
  val dv: Double = readDouble()
  val s1: String = toStr(iv)
  val s2: String = toStr(dv)
  val s3: String = toStr(line)
  val s4: String = toStr(())
  val trunc: Int = toInt(dv)
  val len: Int = strLength(line)
  val sub: String = subStr(line, 0, 1)
  val code: Int = ord(line, 0)
  val ch: String = chr(65)
  print(s1)
  print(s2)
  print(s3)
  print(s4)
  print(trunc)
  print(len)
  print(sub)
  print(code)
  print(ch)
)IFJ");
}

TEST(E2EValidTest, SpecExampleFactorial) {
  ExpectSuccess(R"IFJ(// Zakladni zadani: vstup, val/var, podminky, cyklus, funkce, rekurze.
import ifj26.*

def factorialIterative(n: Int): Int =
  var result = 1
  var i: Int = 2
  while i <= n do
    result = result * i
    i = i + 1
  result

def factorialRecursive(n: Int): Int =
  if n <= 1 then
    return 1
  else
    val previous = n - 1
    val smaller = factorialRecursive(previous)
    return n * smaller

@main def factorialExample(): Unit =
  val n = readInt()
  if n < 0 then
    print("Use an integer from 0 to 12.\n")
  else
    if n > 12 then
      print("Use an integer from 0 to 12.\n")
    else
      val iterative = factorialIterative(n)
      val recursive = factorialRecursive(n)
      print("iterative: ")
      print(iterative)
      print("\nrecursive: ")
      print(recursive)
      print("\n")
)IFJ");
}

TEST(E2EValidTest, SpecExampleStrings) {
  ExpectSuccess(
      R"IFJ(// Zakladni zadani: retezce, vestavene funkce, return, implicitni konverze Int->Double
import ifj26.*

def withoutLineFeed(text: String): String =
  val length = strLength(text)
  if length == 0 then
    return text
  else
    val last = length - 1
    val code = ord(text, last)
    if code == 10 then
      return subStr(text, 0, last)
    else
      return text

def reverse(text: String): String =
  val length = strLength(text)
  var index = length - 1
  var result = ""
  while index >= 0 do
    val code = ord(text, index)
    val character = chr(code)
    result = result + character
    index = index - 1
  result

def prefix(text: String): String =
  val length = strLength(text)
  var end = length
  if length > 3 then
    end = 3
  else
    ()
  if length == 0 then
    return ""
  else
    return subStr(text, 0, end)

def halfLength(length: Int): Double = length / 2.0

def showLine(text: String): Unit =
  print(text)
  print("\n")

@main def stringsExample(): Unit =
  val raw = readLine()
  val text = withoutLineFeed(raw)
  val backwards = reverse(text)
  val first = prefix(text)
  val length = strLength(text)
  val half = halfLength(length)
  val halfText = toStr(half)
  showLine(backwards)
  showLine(first)
  print("length: ")
  print(length)
  print("\nhalf: ")
  showLine(halfText)
)IFJ");
}

// ============================================================================
// 2. LEXICAL ERRORS (Expected Exit Code: 1)
// ============================================================================

TEST(E2ELexicalErrorTest, TabIndentation) {
  ExpectError("import ifj26.*\n@main def main(): Unit =\n\tval x = 1\n", 1);
}

TEST(E2ELexicalErrorTest, UnknownCharacters) {
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  val x = $1\n", 1);
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  val x = 1 ~ 2\n", 1);
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  val `x` = 1\n", 1);
}

TEST(E2ELexicalErrorTest, LeadingZeroInIntLiteral) {
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  val x = 0123\n", 1);
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  val x = 00\n", 1);
}

TEST(E2ELexicalErrorTest, UnsupportedNumericFormatsAndSuffixes) {
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  val x = 0x10\n", 1);
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  val x = 123L\n", 1);
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  val x = 1.5f\n", 1);
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  val x = 1.5F\n", 1);
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  val x = 1.\n", 1);
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  val x = 1e\n", 1);
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  val x = 1e+\n", 1);
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  val x = 1_\n", 1);
}

TEST(E2ELexicalErrorTest, UnterminatedStringLiteral) {
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  val s = \"hello\n", 1);
}

TEST(E2ELexicalErrorTest, RawNewlineInsideSingleLineString) {
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  val s = \"line1\nline2\"\n", 1);
}

TEST(E2ELexicalErrorTest, InvalidEscapeSequences) {
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  val s = \"\\a\"\n", 1);
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  val s = \"\\x41\"\n", 1);
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  val s = \"\\'\"\n", 1);
}

TEST(E2ELexicalErrorTest, UnterminatedMultilineString) {
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  val s = \"\"\"unclosed\n", 1);
}

TEST(E2ELexicalErrorTest, UnterminatedBlockComments) {
  ExpectError("import ifj26.*\n/* unclosed comment\n@main def main(): Unit = ()\n", 1);
  ExpectError("import ifj26.*\n/* outer /* nested */ still open\n@main def main(): Unit = ()\n", 1);
}

TEST(E2ELexicalErrorTest, StandaloneUnderscoreNotAnIdentifier) {
  // Standalone '_' is reserved for extensions and is not a valid identifier
  ExpectErrorOneOf("import ifj26.*\n@main def main(): Unit =\n  val _ = 1\n", {1, 2});
}

// ============================================================================
// 3. SYNTACTIC ERRORS (Expected Exit Code: 2)
// ============================================================================

TEST(E2ESyntaxErrorTest, EmptyOrCommentsOnlyInput) {
  ExpectError("", 2);
  ExpectError("   \n  // only comments\n/* block */\n", 2);
}

TEST(E2ESyntaxErrorTest, MissingOrMalformedProlog) {
  ExpectError("@main def main(): Unit = ()\n", 2);
  ExpectError("import ifj25.*\n@main def main(): Unit = ()\n", 2);
  ExpectError("import ifj26\n@main def main(): Unit = ()\n", 2);
}

TEST(E2ESyntaxErrorTest, DuplicateProlog) {
  ExpectError(R"IFJ(import ifj26.*
import ifj26.*
@main def main(): Unit = ()
)IFJ",
              2);
}

TEST(E2ESyntaxErrorTest, TopLevelStatementsNotAllowed) {
  ExpectError(R"IFJ(import ifj26.*
val globalX = 10
@main def main(): Unit = ()
)IFJ",
              2);
}

TEST(E2ESyntaxErrorTest, CurlyBraceBlocksNotAllowed) {
  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit = {
  print(1)
}
)IFJ",
              2);
}

TEST(E2ESyntaxErrorTest, EmptyBlocksNotAllowed) {
  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
)IFJ",
              2);

  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  if 1 < 2 then
  else
    ()
)IFJ",
              2);

  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  while 1 < 0 do
)IFJ",
              2);
}

TEST(E2ESyntaxErrorTest, BrokenIndentation) {
  // Block body not indented more than header
  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
val x = 1
)IFJ",
              2);

  // Misaligned statement inside block
  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  val x = 1
   val y = 2
)IFJ",
              2);

  // Dedent to non-matching indentation level
  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  if 1 < 2 then
      val x = 1
    val y = 2
  else
    ()
)IFJ",
              2);

  // Misaligned else
  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  if 1 < 2 then
    ()
    else
    ()
)IFJ",
              2);
}

TEST(E2ESyntaxErrorTest, MultilineParensInsufficientIndentation) {
  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  val x = (
  1 + 2
  )
)IFJ",
              2);
}

TEST(E2ESyntaxErrorTest, TrailingCommaWithoutNewline) {
  ExpectError(R"IFJ(import ifj26.*
def f(a: Int,): Int = a
@main def main(): Unit = ()
)IFJ",
              2);
}

TEST(E2ESyntaxErrorTest, BaseSpecDisallowsIfWithoutElse) {
  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  if 1 < 2 then
    print(1)
)IFJ",
              2);
}

TEST(E2ESyntaxErrorTest, BaseSpecDisallowsIfAsExpression) {
  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  val x = if 1 < 2 then 1 else 2
)IFJ",
              2);
}

TEST(E2ESyntaxErrorTest, BaseSpecDisallowsFunexp) {
  // Function call inside expression
  ExpectError(R"IFJ(import ifj26.*
def f(): Int = 1
@main def main(): Unit =
  val x = 1 + f()
)IFJ",
              2);

  // Compound expression as function argument
  ExpectError(R"IFJ(import ifj26.*
def f(x: Int): Int = x
@main def main(): Unit =
  val y = f(1 + 2)
)IFJ",
              2);

  // Nested function call as argument
  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  print(toStr(5))
)IFJ",
              2);
}

TEST(E2ESyntaxErrorTest, UninitializedVariableAndUntypedParam) {
  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  var x: Int
)IFJ",
              2);

  ExpectError(R"IFJ(import ifj26.*
def f(x): Int = x
@main def main(): Unit = ()
)IFJ",
              2);
}

TEST(E2ESyntaxErrorTest, MissingKeywordsInControlStructures) {
  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  if 1 < 2
    ()
  else
    ()
)IFJ",
              2);

  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  while 1 < 2
    ()
)IFJ",
              2);
}

TEST(E2ESyntaxErrorTest, UnfinishedExpressionAcrossLines) {
  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  val x = 1 +
    2
)IFJ",
              2);
}

TEST(E2ESyntaxErrorTest, BaseKeywordAsIdentifier) {
  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  val while = 1
)IFJ",
              2);

  ExpectError(R"IFJ(import ifj26.*
def if(): Unit = ()
@main def main(): Unit = ()
)IFJ",
              2);
}

TEST(E2ESyntaxErrorTest, ChainedRelationalOperatorsNotAllowed) {
  ExpectErrorOneOf(R"IFJ(import ifj26.*
@main def main(): Unit =
  if 1 < 2 < 3 then
    ()
  else
    ()
)IFJ",
                   {2, 6});
}

// ============================================================================
// 4. SEMANTIC ERRORS — UNDEFINED / MISSING @main (Expected Exit Code: 3)
// ============================================================================

TEST(E2EUndefinedErrorTest, MissingMainFunction) {
  ExpectError(R"IFJ(import ifj26.*
def helper(): Int = 42
)IFJ",
              3);

  ExpectError("import ifj26.*\n", 3);
}

TEST(E2EUndefinedErrorTest, UndefinedVariable) {
  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  val x = unknownVar + 1
)IFJ",
              3);

  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  unknownVar = 5
)IFJ",
              3);
}

TEST(E2EUndefinedErrorTest, VariableUsedBeforeDeclaration) {
  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  print(x)
  val x = 10
)IFJ",
              3);
}

TEST(E2EUndefinedErrorTest, VariableOutOfScope) {
  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  if 1 < 2 then
    val inner = 42
  else
    ()
  print(inner)
)IFJ",
              3);

  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  var i = 0
  while i < 1 do
    val loopVar = 1
    i = i + 1
  print(loopVar)
)IFJ",
              3);
}

TEST(E2EUndefinedErrorTest, SelfReferencingInitializer) {
  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  val x = x + 1
)IFJ",
              3);
}

TEST(E2EUndefinedErrorTest, UndefinedFunctionCall) {
  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  doesNotExist(1)
)IFJ",
              3);
}

// ============================================================================
// 5. SEMANTIC ERRORS — REDEFINITION (Expected Exit Code: 4)
// ============================================================================

TEST(E2ERedefinitionErrorTest, MultipleMainFunctions) {
  ExpectError(R"IFJ(import ifj26.*
@main def first(): Unit = ()
@main def second(): Unit = ()
)IFJ",
              4);
}

TEST(E2ERedefinitionErrorTest, DuplicateFunctionNameNoOverloading) {
  ExpectError(R"IFJ(import ifj26.*
def foo(a: Int): Int = a
def foo(a: Int, b: Int): Int = a + b
@main def main(): Unit = ()
)IFJ",
              4);
}

TEST(E2ERedefinitionErrorTest, DuplicateParameterName) {
  ExpectError(R"IFJ(import ifj26.*
def foo(a: Int, a: Double): Int = 0
@main def main(): Unit = ()
)IFJ",
              4);
}

TEST(E2ERedefinitionErrorTest, DuplicateVariableInSameBlock) {
  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  val x = 1
  val x = 2
)IFJ",
              4);

  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  val x = 1
  var x = 2
)IFJ",
              4);
}

TEST(E2ERedefinitionErrorTest, RedefiningParameterInFunctionTopBlock) {
  ExpectError(R"IFJ(import ifj26.*
def foo(x: Int): Int =
  val x = 5
  x
@main def main(): Unit = ()
)IFJ",
              4);
}

// ============================================================================
// 6. SEMANTIC ERRORS — CALL ARITY / ARG TYPES / @main PARAMS (Exit Code: 5)
// ============================================================================

TEST(E2ECallErrorTest, MainWithParameters) {
  ExpectError(R"IFJ(import ifj26.*
@main def main(x: Int): Unit = ()
)IFJ",
              5);
}

TEST(E2ECallErrorTest, UserFunctionWrongArity) {
  ExpectError(R"IFJ(import ifj26.*
def add(a: Int, b: Int): Int = a + b
@main def main(): Unit =
  val r = add(1)
)IFJ",
              5);

  ExpectError(R"IFJ(import ifj26.*
def add(a: Int, b: Int): Int = a + b
@main def main(): Unit =
  val r = add(1, 2, 3)
)IFJ",
              5);
}

TEST(E2ECallErrorTest, UserFunctionWrongArgType) {
  // No implicit Double -> Int narrowing
  ExpectError(R"IFJ(import ifj26.*
def f(x: Int): Int = x
@main def main(): Unit =
  val r = f(1.5)
)IFJ",
              5);

  ExpectError(R"IFJ(import ifj26.*
def f(x: Int): Int = x
@main def main(): Unit =
  val r = f("hello")
)IFJ",
              5);
}

TEST(E2ECallErrorTest, BuiltinWrongArity) {
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  print()\n", 5);
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  print(1, 2)\n", 5);
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  val x = readInt(1)\n", 5);
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  val s = subStr(\"ab\", 0)\n", 5);
}

TEST(E2ECallErrorTest, BuiltinWrongArgTypes) {
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  val x = toInt(\"5\")\n", 5);
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  val x = strLength(42)\n", 5);
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  val s = subStr(\"abc\", 0.5, 1)\n", 5);
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  val c = ord(123, 0)\n", 5);
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  val s = chr(65.0)\n", 5);
  ExpectError("import ifj26.*\n@main def main(): Unit =\n  val s = chr(\"A\")\n", 5);
}

// ============================================================================
// 7. SEMANTIC ERRORS — TYPE COMPATIBILITY & INFERENCE (Exit Code: 6)
// ============================================================================

TEST(E2ETypeErrorTest, MainNonUnitReturnType) {
  ExpectError(R"IFJ(import ifj26.*
@main def main(): Int = 0
)IFJ",
              6);

  ExpectError(R"IFJ(import ifj26.*
@main def main() = 42
)IFJ",
              6);
}

TEST(E2ETypeErrorTest, VariableInitializationAndAssignmentMismatch) {
  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  val x: Int = 2.5
)IFJ",
              6);

  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  val s: String = 123
)IFJ",
              6);

  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  var x = 10
  x = 3.14
)IFJ",
              6);

  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  var s = "abc"
  s = 1
)IFJ",
              6);
}

TEST(E2ETypeErrorTest, ArithmeticAndStringOperatorTypeErrors) {
  // No implicit Int -> String concatenation
  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  val s = "num: " + 1
)IFJ",
              6);

  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  val s = "a" - "b"
)IFJ",
              6);

  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  val s = "a" * 3
)IFJ",
              6);

  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  val x = -"hello"
)IFJ",
              6);

  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  val u = ()
  val x = u + 1
)IFJ",
              6);
}

TEST(E2ETypeErrorTest, RelationalOperatorTypeErrors) {
  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  if "abc" < 5 then
    ()
  else
    ()
)IFJ",
              6);

  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  if "1" == 1 then
    ()
  else
    ()
)IFJ",
              6);

  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  if () < () then
    ()
  else
    ()
)IFJ",
              6);
}

TEST(E2ETypeErrorTest, NonBooleanControlConditions) {
  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  if 1 then
    ()
  else
    ()
)IFJ",
              6);

  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  while "yes" do
    ()
)IFJ",
              6);
}

TEST(E2ETypeErrorTest, StoringInternalBooleanInBaseSpec) {
  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  val b = 1 < 2
)IFJ",
              6);
}

TEST(E2ETypeErrorTest, ReturnTypeMismatch) {
  ExpectError(R"IFJ(import ifj26.*
def f(): Int = 1.5
@main def main(): Unit = ()
)IFJ",
              6);

  ExpectError(R"IFJ(import ifj26.*
def f(): Int =
  return "wrong"
@main def main(): Unit = ()
)IFJ",
              6);

  // Ends with assignment (Unit) in Int function
  ExpectError(R"IFJ(import ifj26.*
def f(): Int =
  var x = 1
  x = 2
@main def main(): Unit = ()
)IFJ",
              6);

  // Ends with if/else where one branch doesn't return in Int function
  ExpectError(R"IFJ(import ifj26.*
def f(x: Int): Int =
  if x > 0 then
    return 1
  else
    val y = 2
@main def main(): Unit = ()
)IFJ",
              6);
}

TEST(E2ETypeErrorTest, MissingExplicitReturnTypeForReturnOrRecursion) {
  // Explicit return requires explicit return type in header
  ExpectError(R"IFJ(import ifj26.*
def f() =
  return 1
@main def main(): Unit = ()
)IFJ",
              6);

  // Direct recursion requires explicit return type
  ExpectError(R"IFJ(import ifj26.*
def rec(n: Int) =
  if n <= 0 then
    return 0
  else
    val prev = n - 1
    val r = rec(prev)
    return r
@main def main(): Unit = ()
)IFJ",
              6);

  // Mutual recursion requires explicit return type
  ExpectError(R"IFJ(import ifj26.*
def a(n: Int) = b(n)
def b(n: Int): Int = a(n)
@main def main(): Unit = ()
)IFJ",
              6);
}

TEST(E2ETypeErrorTest, TypeCheckAppliedToUnreachableCode) {
  ExpectError(R"IFJ(import ifj26.*
def f(): Int =
  return 1
  val bad: Int = "still checked"
@main def main(): Unit = ()
)IFJ",
              6);
}

// ============================================================================
// 8. SEMANTIC ERRORS — IMMUTABILITY (Expected Exit Code: 7)
// ============================================================================

TEST(E2EImmutabilityErrorTest, ReassignValInSameScope) {
  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  val x = 10
  x = 20
)IFJ",
              7);
}

TEST(E2EImmutabilityErrorTest, ReassignOuterValInInnerBlock) {
  ExpectError(R"IFJ(import ifj26.*
@main def main(): Unit =
  val x = 10
  if x > 0 then
    x = 5
  else
    ()
)IFJ",
              7);
}

TEST(E2EImmutabilityErrorTest, ReassignFunctionParameter) {
  ExpectError(R"IFJ(import ifj26.*
def f(x: Int): Int =
  x = x + 1
  x
@main def main(): Unit = ()
)IFJ",
              7);
}

// ============================================================================
// 9. EDGE CASES, BOUNDARY CONDITIONS & ROBUSTNESS
// ============================================================================

TEST(E2EEdgeCaseTest, BareReturnInNonUnitFunctionRejected) {
  // Spec section 2.3 marks violation of return rules as error 6;
  // section 6 lists disallowed return under error 10.
  ExpectErrorOneOf(R"IFJ(import ifj26.*
def f(): Int =
  return
@main def main(): Unit = ()
)IFJ",
                   {6, 10});
}

TEST(E2EEdgeCaseTest, DeeplyNestedParenthesesAndBlocks) {
  std::ostringstream oss;
  oss << "import ifj26.*\n@main def main(): Unit =\n";
  oss << "  val expr = ";
  const int paren_depth = 60;
  for (int i = 0; i < paren_depth; ++i) {
    oss << "(";
  }
  oss << "1 + 2";
  for (int i = 0; i < paren_depth; ++i) {
    oss << ")";
  }
  oss << "\n";

  const int block_depth = 20;
  for (int i = 0; i < block_depth; ++i) {
    oss << std::string(static_cast<size_t>(2 + i * 2), ' ') << "if expr > 0 then\n";
  }
  oss << std::string(static_cast<size_t>(2 + block_depth * 2), ' ') << "print(expr)\n";
  for (int i = block_depth - 1; i >= 0; --i) {
    oss << std::string(static_cast<size_t>(2 + i * 2), ' ') << "else\n"
        << std::string(static_cast<size_t>(4 + i * 2), ' ') << "()\n";
  }

  ExpectSuccess(oss.str());
}

TEST(E2EEdgeCaseTest, ManyVariablesAndFunctions) {
  std::ostringstream oss;
  oss << "import ifj26.*\n";
  for (int i = 0; i < 50; ++i) {
    oss << "def fn" << i << "(x: Int): Int = x + " << i << "\n";
  }
  oss << "@main def main(): Unit =\n";
  oss << "  var acc = 0\n";
  for (int i = 0; i < 50; ++i) {
    oss << "  val v" << i << " = fn" << i << "(acc)\n";
    oss << "  acc = v" << i << "\n";
  }
  oss << "  print(acc)\n";

  ExpectSuccess(oss.str());
}

TEST(E2EEdgeCaseTest, LargeInputWithEarlyErrorHandlesBrokenPipeCleanly) {
  // Exceeds typical 64 KB OS pipe buffer to verify parent handles EPIPE cleanly
  std::string large = "@bad_prolog\n";
  large.append(128 * 1024, ' ');
  large.append("\n");

  CompilerResult res = RunCompiler(large);
  ASSERT_FALSE(res.timed_out);
  ASSERT_EQ(res.term_signal, 0);
  EXPECT_NE(res.exit_code, 0);
}

TEST(E2EEdgeCaseTest, ExtensionSyntaxRejectedInBaseCompiler) {
  // BOOLTHEN extension program must not be accepted as a valid base program
  const std::string boolthen_program = R"IFJ(import ifj26.*

def negate(value: Boolean): Boolean = !value

@main def boolthenExample(): Unit =
  val enabled = readBoolean()
  if !enabled then
    print("false")
)IFJ";

  CompilerResult res = RunCompiler(boolthen_program);
  ASSERT_FALSE(res.timed_out);
  ASSERT_EQ(res.term_signal, 0);
  EXPECT_NE(res.exit_code, 0);
}

}  // namespace