// Copyright (C) 2014 Stephen Leake <stephen_leake@stephe-leake.org>
// Copyright (C) 2007 Zack Weinberg <zackw@panix.com>
//
// This program is made available under the GNU GPL version 2.0 or
// greater. See the accompanying file COPYING for details.
//
// This program is distributed WITHOUT ANY WARRANTY; without even the
// implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR
// PURPOSE.

#include "base.hh"
#include "pcrewrap.hh"
#include "sanity.hh"
#include <cstring>
#include <map>
#include <memory>
#include <utility>
#include <vector>

// PCRE2 is preferred; the original PCRE is only used on systems lacking a
// recent enough PCRE2 (see MTN_FIND_PCRE in m4/library.m4).
#ifdef HAVE_PCRE2
#define PCRE2_CODE_UNIT_WIDTH 8
#include <pcre2.h>
#define PCRE_FLAG(x) PCRE2_##x
#else
// This dirty trick is necessary to prevent the 'pcre' typedef defined by
// pcre.h from colliding with namespace pcre.
#define pcre pcre_t
#include "pcre.h"
#undef pcre
#define PCRE_FLAG(x) PCRE_##x
#endif

using std::make_pair;
using std::map;
using std::pair;
using std::string;
using std::unique_ptr;
using std::vector;

static NORETURN(void pcre_compile_error(int errcode, char const * err,
                                        int erroff, char const * pattern,
                                        origin::type caused_by));
static NORETURN(void pcre_exec_error(int errcode,
                                     origin::type subject_from));

inline unsigned int
flags_to_internal(pcre::flags f)
{
  using namespace pcre;
#define C(f_, x) (((f_) & (x)) ? PCRE_FLAG(x) : 0)
  unsigned int i = 0;
  i |= C(f, ANCHORED);
  i |= C(f, NOTBOL);
  i |= C(f, NOTEOL);
  i |= C(f, NOTEMPTY);
  i |= C(f, CASELESS);
  i |= C(f, DOLLAR_ENDONLY);
  i |= C(f, DOTALL);
  i |= C(f, DUPNAMES);
  i |= C(f, EXTENDED);
  i |= C(f, FIRSTLINE);
  i |= C(f, MULTILINE);
  i |= C(f, UNGREEDY);
#undef C
  return i;
}

namespace pcre
{
  // The compiled form of a pattern, along with everything needed to match
  // against it. This is the only part that depends on the PCRE version.
  class compiled_regex
  {
  public:
    compiled_regex(char const * pattern, flags options, origin::type whence);
    ~compiled_regex();

    // If MATCHES is not null, it is filled with the text matched by the
    // entire pattern, followed by one entry per capture group (empty for
    // those groups which did not participate in the match).
    bool match(string const & subject, origin::type subject_origin,
               flags options, vector<string> * matches) const;

  private:
    compiled_regex(compiled_regex const &);
    compiled_regex & operator=(compiled_regex const &);

#ifdef HAVE_PCRE2
    pcre2_code * code;
    pcre2_match_data * match_data;
#else
    pcre_t * code;
    pcre_extra * extra;
#endif
  };

#ifdef HAVE_PCRE2

  compiled_regex::compiled_regex(char const * pattern, flags options,
                                 origin::type whence)
    : code(0), match_data(0)
  {
    int errcode;
    PCRE2_SIZE erroff;
    code = pcre2_compile(reinterpret_cast<PCRE2_SPTR>(pattern),
                         PCRE2_ZERO_TERMINATED, flags_to_internal(options),
                         &errcode, &erroff, 0);
    if (!code)
      {
        PCRE2_UCHAR err[256];
        pcre2_get_error_message(errcode, err, sizeof(err));
        pcre_compile_error(errcode, reinterpret_cast<char const *>(err),
                           static_cast<int>(erroff), pattern, whence);
      }

    match_data = pcre2_match_data_create_from_pattern(code, 0);
    if (!match_data)
      {
        pcre2_code_free(code);
        throw std::bad_alloc();
      }
  }

  compiled_regex::~compiled_regex()
  {
    pcre2_match_data_free(match_data);
    pcre2_code_free(code);
  }

  bool
  compiled_regex::match(string const & subject, origin::type subject_origin,
                        flags options, vector<string> * matches) const
  {
    // Since 10.30, PCRE2 keeps its backtracking state on the heap, so there
    // is no need to impose a recursion limit; its default limits on heap
    // usage and match effort still apply.
    int rc = pcre2_match(code,
                         reinterpret_cast<PCRE2_SPTR>(subject.data()),
                         subject.size(), 0, flags_to_internal(options),
                         match_data, 0);
    if (rc == PCRE2_ERROR_NOMATCH)
      return false;
    else if (rc < 0)
      pcre_exec_error(rc, subject_origin); // throws

    // match_data was sized to fit the pattern
    I(rc != 0);

    if (matches)
      {
        PCRE2_SIZE const * ovector = pcre2_get_ovector_pointer(match_data);
        uint32_t const count = pcre2_get_ovector_count(match_data);
        for (uint32_t i = 0; i < count; ++i)
          {
            string match;
            if (ovector[2*i] != PCRE2_UNSET)
              match.assign(subject, ovector[2*i],
                           ovector[2*i+1] - ovector[2*i]);
            matches->push_back(match);
          }
      }
    return true;
  }

#else // !HAVE_PCRE2

  static NORETURN(void pcre_study_error(char const * err,
                                        char const * pattern));

  static void
  pcre_study_error(char const * err, char const * pattern)
  {
    // This interface doesn't even *have* error codes.
    // If the error is not out-of-memory, it's a bug.
    if (!std::strcmp(err, "failed to get memory"))
      throw std::bad_alloc();
    else
      throw oops((F("while studying regex '%s': %s") % pattern % err)
                 .str().c_str());
  }

  compiled_regex::compiled_regex(char const * pattern, flags options,
                                 origin::type whence)
    : code(0), extra(0)
  {
    int errcode;
    int erroff;
    char const * err;
    code = pcre_compile2(pattern, flags_to_internal(options),
                         &errcode, &err, &erroff, 0);
    if (!code)
      pcre_compile_error(errcode, err, erroff, pattern, whence);

    extra = pcre_study(code, 0, &err);
    if (err)
      {
        pcre_free(code);
        pcre_study_error(err, pattern);
      }
    if (!extra)
      {
        // I resent that C++ requires this cast.
        extra = (pcre_extra *)pcre_malloc(sizeof(pcre_extra));
        if (!extra)
          {
            pcre_free(code);
            throw std::bad_alloc();
          }
        std::memset(extra, 0, sizeof(pcre_extra));
      }

    // We set a fairly low recursion depth to avoid stack overflow.
    // Per pcrestack(3), one should assume 500 bytes per recursion;
    // it should be safe to let pcre have a megabyte of stack, so
    // that's a depth of 2000, give or take.  (For reference, the
    // default stack limit on Linux is 8MB.)
    extra->flags |= PCRE_EXTRA_MATCH_LIMIT_RECURSION;
    extra->match_limit_recursion = 2000;
  }

  compiled_regex::~compiled_regex()
  {
    pcre_free(extra);
    pcre_free(code);
  }

  bool
  compiled_regex::match(string const & subject, origin::type subject_origin,
                        flags options, vector<string> * matches) const
  {
    // retrieve the capture count of the pattern from pcre_fullinfo,
    // because pcre_exec might not signal trailing unmatched subpatterns
    // i.e. if "abc" matches "(abc)(de)?", the match count is two, not
    // the expected three
    int cap_count = 0;
    int rc = pcre_fullinfo(code, extra, PCRE_INFO_CAPTURECOUNT, &cap_count);
    I(rc == 0);

    // the complete regex is captured as well
    cap_count += 1;

    vector<int> ovector(cap_count * 3);
    rc = pcre_exec(code, extra, subject.data(), subject.size(),
                   0, flags_to_internal(options),
                   &ovector[0], ovector.size());
    if (rc == PCRE_ERROR_NOMATCH)
      return false;
    else if (rc < 0)
      pcre_exec_error(rc, subject_origin); // throws

    // since we dynamically set the work size, we should
    // always get either a negative (error) or >= 1 match count
    I(rc != 0);

    if (matches)
      for (int i = 0; i < cap_count; ++i)
        {
          string match;
          // not an empty match
          if (ovector[2*i] != -1 && ovector[2*i+1] != -1)
            match.assign(subject, ovector[2*i], ovector[2*i+1] - ovector[2*i]);
          matches->push_back(match);
        }
    return true;
  }

#endif // HAVE_PCRE2

  // Compiling is expensive compared to matching and the same few patterns
  // are used over and over, so compiled patterns are kept until exit. Be sure
  // to key on the text of the pattern: callers may well reuse a buffer.
  typedef map<pair<string, flags>, unique_ptr<compiled_regex const> >
    regex_cache;
  static regex_cache compiled;

  void regex::init(char const * pattern, flags options)
  {
    unique_ptr<compiled_regex const> & entry
      = compiled[make_pair(string(pattern), options)];
    if (!entry)
      entry.reset(new compiled_regex(pattern, options, made_from));
    impl = entry.get();
  }

  regex::regex(char const * pattern, origin::type whence, flags options)
    : made_from(whence)
  {
    this->init(pattern, options);
  }

  regex::regex(string const & pattern, origin::type whence, flags options)
    : made_from(whence)
  {
    this->init(pattern.c_str(), options);
  }

  regex::~regex()
  {
  }

  bool
  regex::match(string const & subject, origin::type subject_origin,
               flags options) const
  {
    return impl->match(subject, subject_origin, options, 0);
  }

  bool
  regex::match(string const & subject, origin::type subject_origin,
               vector<string> & matches, flags options) const
  {
    matches.clear();
    return impl->match(subject, subject_origin, options, &matches);
  }

  string
  library_version()
  {
#ifdef HAVE_PCRE2
    char version[64];
    int rc = pcre2_config(PCRE2_CONFIG_VERSION, 0);
    I(rc > 0 && static_cast<size_t>(rc) <= sizeof(version));
    pcre2_config(PCRE2_CONFIG_VERSION, version);
    return version;
#else
    return pcre_version();
#endif
  }

  string
  header_version()
  {
#ifdef HAVE_PCRE2
    return (FL("%d.%d") % PCRE2_MAJOR % PCRE2_MINOR).str();
#else
    return (FL("%d.%d") % PCRE_MAJOR % PCRE_MINOR).str();
#endif
  }
} // namespace pcre

// When the library returns an error, these functions discriminate between
// bugs in monotone and user errors in regexp writing.
static void
pcre_compile_error(int errcode, char const * err,
                   int erroff, char const * pattern,
                   origin::type caused_by)
{
  switch (errcode)
    {
#ifdef HAVE_PCRE2
    case PCRE2_ERROR_HEAP_FAILED:
      throw std::bad_alloc();

    case PCRE2_ERROR_INTERNAL_UNEXPECTED_REPEAT:
    case PCRE2_ERROR_NULL_PATTERN:
    case PCRE2_ERROR_BAD_OPTIONS:
    case PCRE2_ERROR_INTERNAL_CODE_OVERFLOW:
    case PCRE2_ERROR_INTERNAL_STUDY_ERROR:
    case PCRE2_ERROR_INTERNAL_OVERRAN_WORKSPACE:
    case PCRE2_ERROR_INTERNAL_MISSING_SUBPATTERN:
    case PCRE2_ERROR_INTERNAL_UNKNOWN_NEWLINE:
    case PCRE2_ERROR_INTERNAL_PARSED_OVERFLOW:
    case PCRE2_ERROR_INTERNAL_BAD_CODE_LOOKBEHINDS:
    case PCRE2_ERROR_INTERNAL_BAD_CODE_AUTO_POSSESS:
    case PCRE2_ERROR_INTERNAL_BAD_CODE:
    case PCRE2_ERROR_INTERNAL_BAD_CODE_IN_SKIP:
#else
    // One of the more entertaining things about the PCRE API is that
    // while the numeric error codes are documented, they do not get
    // symbolic names.
    case 21: // failed to get memory
      throw std::bad_alloc();

    case 10: // [code allegedly not in use]
    case 11: // internal error: unexpected repeat
    case 16: // erroffset passed as NULL
    case 17: // unknown option bit(s) set
    case 19: // [code allegedly not in use]
    case 23: // internal error: code overflow
    case 33: // [code allegedly not in use]
    case 50: // [code allegedly not in use]
    case 52: // internal error: overran compiling workspace
    case 53: // internal error: previously-checked referenced subpattern
             // not found
#endif
      throw oops((F("while compiling regex '%s': %s") % pattern % err)
                 .str().c_str());

    default:
      // PCRE fails to distinguish between errors at no position and errors at
      // character offset 0 in the pattern, so in practice we give the
      // position-ful variant for all errors, but I'm leaving the == -1 check
      // here in case PCRE gets fixed.
      E(false, caused_by, (erroff == -1
                           ? (F("error in regex '%s': %s")
                              % pattern % err)
                           : (F("error near char %d of regex '%s': %s")
                              % (erroff + 1) % pattern % err)
                           ));
    }
}

static void
pcre_exec_error(int errcode,
                origin::type subject_from)
{
  // This interface provides error codes with symbolic constants for them!
  // But it doesn't provide string versions of them.  As most of them
  // indicate bugs in monotone, it's not worth defining our own strings.

  switch(errcode)
    {
    case PCRE_FLAG(ERROR_NOMEMORY):
      throw std::bad_alloc();

    case PCRE_FLAG(ERROR_MATCHLIMIT):
      E(false, subject_from,
        F("backtrack limit exceeded in regular expression matching"));

#ifdef HAVE_PCRE2
    case PCRE2_ERROR_DEPTHLIMIT:
    case PCRE2_ERROR_HEAPLIMIT:
#else
    case PCRE_ERROR_RECURSIONLIMIT:
#endif
      E(false, subject_from,
        F("recursion limit exceeded in regular expression matching"));

#ifndef HAVE_PCRE2
    // We never ask for UTF mode, but PCRE1 patterns can by "(*UTF8)".
    case PCRE_ERROR_BADUTF8:
    case PCRE_ERROR_BADUTF8_OFFSET:
      E(false, subject_from,
        F("invalid UTF-8 sequence found during regular expression matching"));
#endif

    default:
#ifdef HAVE_PCRE2
      // Likewise, for "(*UTF)". There's one error code per kind of defect.
      E(errcode > PCRE2_ERROR_UTF8_ERR1 || errcode < PCRE2_ERROR_UTF8_ERR21,
        subject_from,
        F("invalid UTF-8 sequence found during regular expression matching"));
#endif
      throw oops((F("pcre_exec returned %d") % errcode)
                 .str().c_str());
    }
}

// Local Variables:
// mode: C++
// fill-column: 76
// c-file-style: "gnu"
// indent-tabs-mode: nil
// End:
// vim: et:sw=2:sts=2:ts=2:cino=>2s,{s,\:s,+s,t0,g0,^-2,e-2,n-2,p2s,(0,=s:
