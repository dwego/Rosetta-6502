/*
   DASM listing parser.

   A line looks like
     "     19  f00b\t\t       01 02 03 04*table      .byte 1,2,3,4,5"
   line number, "U" for uninitialised segments, address, " ????" while the
   origin is unknown, up to four bytes, then the source text.
*/
#include "listing.h"

#include "opcodes.h"

#include <ctype.h>
#include <sys/stat.h>

#define FILE_DEPTH 16

/* ---- One line ---- */

static void
copy_word (char *out, size_t size, const char **text)
{
  size_t length = 0;

  while (**text != '\0' && !isspace ((unsigned char)**text))
    {
      if (length + 1 < size)
        out[length++] = **text;
      (*text)++;
    }
  out[length] = '\0';
}

static const char *
skip_blanks (const char *text)
{
  while (*text == ' ' || *text == '\t')
    text++;
  return text;
}

static bool
is_mnemonic (const char *name)
{
  if (strlen (name) != 3)
    return false;

  for (int i = 0; i < 256; i++)
    {
      const char *known = opcode_table[i].name;
      if (tolower ((unsigned char)known[0]) == name[0]
          && tolower ((unsigned char)known[1]) == name[1]
          && tolower ((unsigned char)known[2]) == name[2])
        return true;
    }
  return false;
}

/* op: lower case, without the leading dot and the ".b" style suffix. */
static LineKind
classify (const char *op)
{
  static const struct
  {
    const char *name;
    LineKind kind;
  } directives[] = {
    { "byte", LINE_DATA },  { "word", LINE_DATA }, { "long", LINE_DATA },
    { "dc", LINE_DATA },    { "hex", LINE_DATA },  { "incbin", LINE_DATA },
    { "ds", LINE_FILL },    { "dv", LINE_DATA },   { "align", LINE_ALIGN },
    { "=", LINE_EQUATE },   { "equ", LINE_EQUATE }, { "set", LINE_EQUATE },
    { "eqm", LINE_OTHER },  { "org", LINE_ORG },   { "rorg", LINE_RORG },
    { "rend", LINE_REND },  { "seg", LINE_SEGMENT },
  };

  for (size_t i = 0; i < sizeof directives / sizeof directives[0]; i++)
    if (strcmp (op, directives[i].name) == 0)
      return directives[i].kind;

  return is_mnemonic (op) ? LINE_CODE : LINE_OTHER;
}

static void
parse_source (ListingLine *line, const char *text)
{
  /* Labels start three columns into the source field, operations further. */
  for (int i = 0; i < 3 && *text == ' '; i++)
    text++;

  if (*text != ' ' && *text != '\t' && *text != ';' && *text != '\0')
    {
      copy_word (line->label, sizeof line->label, &text);
      size_t length = strlen (line->label);
      if (length > 1 && line->label[length - 1] == ':')
        line->label[length - 1] = '\0';
    }

  text = skip_blanks (text);
  if (*text == ';')
    return;

  char op[24];
  copy_word (op, sizeof op, &text);

  char *name = op[0] == '.' ? op + 1 : op;
  for (char *c = name; *c != '\0'; c++)
    *c = (char)tolower ((unsigned char)*c);
  char *suffix = strchr (name, '.');
  bool uninitialised_segment
      = suffix != NULL && strncmp (name, "seg.u", 5) == 0;
  if (suffix != NULL)
    *suffix = '\0';

  snprintf (line->op, sizeof line->op, "%s", name);
  line->kind = classify (name);
  if (line->kind == LINE_SEGMENT)
    line->uninitialised = uninitialised_segment;

  text = skip_blanks (text);
  size_t length = 0;
  bool quoted = false;
  while (*text != '\0' && (quoted || *text != ';')
         && length + 1 < sizeof line->operand)
    {
      if (*text == '"')
        quoted = !quoted;
      line->operand[length++] = *text++;
    }
  while (length > 0 && isspace ((unsigned char)line->operand[length - 1]))
    length--;
  line->operand[length] = '\0';
}

/* The byte field is seven spaces, hex pairs and maybe "*". */
static bool
parse_bytes (ListingLine *line, const char *field, const char **end)
{
  if (strncmp (field, "       ", 7) != 0
      || !isxdigit ((unsigned char)field[7]))
    return false;

  const char *text = field + 7;
  while (line->shown < 4 && isxdigit ((unsigned char)text[0])
         && isxdigit ((unsigned char)text[1]))
    {
      char pair[3] = { text[0], text[1], '\0' };
      line->bytes[line->shown++] = (Byte)strtoul (pair, NULL, 16);
      text += 2;
      if (text[0] == ' ' && isxdigit ((unsigned char)text[1]))
        text++;
    }

  if (*text == '*')
    {
      line->truncated = true;
      text++;
    }
  /* The source follows at once: a label may touch the last byte. */
  while (*text == ' ')
    text++;

  *end = text;
  return true;
}

/* False for headers, symbol dumps and lines that were not assembled. */
static bool
parse_line (ListingLine *line, const char *text)
{
  char *end = NULL;
  long number = strtol (text, &end, 10);

  if (end == text || *end != ' ')
    return false;

  text = end + 1;
  bool uninitialised = *text == 'U';
  if (*text == 'U' || *text == ' ')
    text++;

  unsigned long address = strtoul (text, &end, 16);
  if (end == text)
    return false;
  text = end;
  if (strncmp (text, " ????", 5) == 0)
    text += 5;

  memset (line, 0, sizeof *line);
  line->number = (int)number;
  line->address = (DWord)address;
  line->uninitialised = uninitialised;

  /* Walk the tab separated fields up to the source. */
  while (*text == '\t')
    {
      text++;
      const char *after;
      if (parse_bytes (line, text, &after))
        {
          text = after;
          if (*text == '\t')
            text++;
          break;
        }
      line->shown = 0;
      line->truncated = false;
      if (strncmp (text, "  -", 3) == 0)
        return false; /* skipped by a conditional */
      if (*text != '\t')
        break;
    }

  parse_source (line, text);
  return true;
}

/* ---- Lengths ---- */

/* The number of bytes a data list such as 1,2,"ab" produces. */
static DWord
count_items (const char *operand, unsigned width)
{
  DWord count = 0;
  bool quoted = false, item = false;
  int depth = 0;

  for (const char *c = operand;; c++)
    {
      if (*c == '"')
        {
          quoted = !quoted;
          item = true;
        }
      else if (quoted && *c != '\0')
        count += width;
      else if (*c == '\0' || (*c == ',' && depth == 0))
        {
          if (item && (c == operand || c[-1] != '"'))
            count += width;
          item = false;
          if (*c == '\0')
            return count;
        }
      else
        {
          depth += *c == '(' || *c == '[';
          depth -= *c == ')' || *c == ']';
          if (!isspace ((unsigned char)*c))
            item = true;
        }
    }
}

static bool
parse_number (const char *text, DWord *value)
{
  int base = 10;

  if (*text == '$')
    base = 16, text++;
  else if (*text == '%')
    base = 2, text++;

  char *end = NULL;
  unsigned long number = strtoul (text, &end, base);

  if (end == text || (*end != '\0' && *end != ','))
    return false;

  *value = (DWord)number;
  return true;
}

/* The length of a truncated line, from its source alone. */
static bool
length_from_source (const ListingLine *line, DWord *length)
{
  if (line->kind == LINE_FILL)
    {
      DWord count;
      if (!parse_number (line->operand, &count))
        return false;
      *length = count;
      return true;
    }

  if (line->kind != LINE_DATA || strcmp (line->op, "hex") == 0
      || strcmp (line->op, "dv") == 0)
    return false;

  unsigned width = strcmp (line->op, "word") == 0 ? 2
                   : strcmp (line->op, "long") == 0 ? 4
                                                    : 1;
  *length = count_items (line->operand, width);
  return *length >= 4;
}

static bool
incbin_size (const char *operand, const char *directory, DWord *size)
{
  char name[96], path[1200];
  snprintf (name, sizeof name, "%s", operand);

  char *start = name;
  if (*start == '"')
    start++;
  start[strcspn (start, "\",")] = '\0';

  if (directory == NULL || start[0] == '/')
    snprintf (path, sizeof path, "%s", start);
  else
    snprintf (path, sizeof path, "%s/%s", directory, start);

  struct stat info;
  if (stat (path, &info) != 0)
    return false;

  *size = (DWord)info.st_size;
  return true;
}

/* The next line that tells where this one ended, or NULL. */
static const ListingLine *
following (const Listing *listing, size_t index)
{
  for (size_t i = index + 1; i < listing->count; i++)
    {
      const ListingLine *next = &listing->lines[i];

      switch (next->kind)
        {
        case LINE_ORG:
        case LINE_RORG:
        case LINE_REND:
        case LINE_SEGMENT:
        case LINE_ALIGN: /* prints the address after the padding */
          return NULL;
        case LINE_EQUATE:
          continue;
        default:
          return next;
        }
    }
  return NULL;
}

/* ---- Segments and relocation ---- */

#define SEGMENTS 32

/* Each segment keeps its own relocated counter. It advances with the bytes
   emitted and, as in DASM, an org does not move it. */
typedef struct
{
  char name[32];
  bool uninitialised, relocated, reserved;
  DWord logical; /* of the next byte, while relocated */
} Segment;

static bool
contains_reserved (const char *name)
{
  static const char word[] = "reserv";

  for (; *name != '\0'; name++)
    {
      size_t i = 0;
      while (word[i] != '\0' && tolower ((unsigned char)name[i]) == word[i])
        i++;
      if (word[i] == '\0')
        return true;
    }
  return false;
}

static Segment *
segment_named (Segment *segments, size_t *count, const char *name)
{
  for (size_t i = 0; i < *count; i++)
    if (strcmp (segments[i].name, name) == 0)
      return &segments[i];

  /* Too many to tell apart: share the last one. */
  if (*count == SEGMENTS)
    return &segments[SEGMENTS - 1];

  Segment *segment = &segments[(*count)++];
  snprintf (segment->name, sizeof segment->name, "%s", name);
  segment->reserved = contains_reserved (name);
  return segment;
}

/* Fill in length and addresses of every line. */
static void
resolve (Listing *listing, const char *directory)
{
  Segment segments[SEGMENTS] = { 0 };
  size_t segment_count = 0;
  Segment *segment = segment_named (segments, &segment_count, "");
  DWord end = 0; /* address after the last emitted byte */

  for (size_t i = 0; i < listing->count; i++)
    {
      ListingLine *line = &listing->lines[i];

      line->physical = line->address;

      if (line->kind == LINE_SEGMENT)
        {
          segment = segment_named (segments, &segment_count, line->operand);
          segment->uninitialised |= line->uninitialised;
          continue;
        }
      line->uninitialised |= segment->uninitialised;
      line->reserved = segment->reserved;
      line->logical = segment->relocated ? segment->logical : line->physical;

      if (strcmp (line->op, "list") == 0
          && (strstr (line->operand, "off") != NULL
              || strstr (line->operand, "OFF") != NULL))
        listing->partial = true;

      if (line->kind == LINE_ORG || line->kind == LINE_REND)
        {
          segment->relocated &= line->kind != LINE_REND;
          end = line->physical;
          continue;
        }
      if (line->kind == LINE_RORG)
        {
          DWord origin;
          segment->relocated = parse_number (line->operand, &origin);
          if (segment->relocated)
            segment->logical = origin;
          continue;
        }

      line->length_known = true;

      if (line->kind == LINE_EQUATE)
        continue;

      if (line->kind == LINE_ALIGN)
        {
          /* Turn it into the padding it produced: from "end" to here. */
          DWord after = line->physical;
          line->length = after > end ? after - end : 0;
          line->address -= line->length;
          line->physical = end;
          line->kind = LINE_FILL;
          if (!segment->relocated)
            line->logical = end;
          segment->logical += line->length;
          end = after;
          continue;
        }

      if (strcmp (line->op, "incbin") == 0)
        line->length_known
            = incbin_size (line->operand, directory, &line->length);
      else if (line->truncated)
        {
          const ListingLine *next = following (listing, i);
          DWord length;

          if (next != NULL && next->address > line->address)
            line->length = next->address - line->address;
          else if (length_from_source (line, &length))
            line->length = length;
          else
            {
              line->length = (DWord)line->shown;
              line->length_known = false;
            }
        }
      else
        line->length = (DWord)line->shown;

      if (line->length > 0)
        {
          end = line->physical + line->length;
          segment->logical += line->length;
        }
    }
}

/* ---- Whole file ---- */

static bool
append (Listing *listing, const ListingLine *line)
{
  if (listing->count == listing->capacity)
    {
      size_t capacity = listing->capacity ? listing->capacity * 2 : 512;
      ListingLine *lines
          = realloc (listing->lines, capacity * sizeof lines[0]);
      if (lines == NULL)
        return false;
      listing->lines = lines;
      listing->capacity = capacity;
    }

  listing->lines[listing->count++] = *line;
  return true;
}

bool
listing_parse (Listing *listing, const char *text, const char *directory)
{
  char files[FILE_DEPTH][64] = { "?" };
  int depth = 0;
  char buffer[512];

  while (*text != '\0')
    {
      size_t length = strcspn (text, "\n");
      size_t copied = length < sizeof buffer - 1 ? length : sizeof buffer - 1;
      memcpy (buffer, text, copied);
      buffer[copied] = '\0';
      buffer[strcspn (buffer, "\r")] = '\0';
      text += length + (text[length] == '\n');

      if (strncmp (buffer, "------- FILE ", 13) == 0)
        {
          /* "name LEVEL n PASS p" enters a file, "name" returns to one. */
          char name[64];
          const char *rest = buffer + 13;
          copy_word (name, sizeof name, &rest);
          const char *level = strstr (rest, "LEVEL ");
          if (level != NULL)
            depth = atoi (level + 6) - 1;
          else
            while (depth > 0 && strcmp (files[depth], name) != 0)
              depth--;
          depth = depth < 0 ? 0 : depth >= FILE_DEPTH ? FILE_DEPTH - 1 : depth;
          snprintf (files[depth], sizeof files[0], "%s", name);
          continue;
        }

      ListingLine line;
      if (!parse_line (&line, buffer))
        continue;
      snprintf (line.file, sizeof line.file, "%s", files[depth]);
      if (!append (listing, &line))
        return false;
    }

  resolve (listing, directory);
  return listing->count > 0;
}

bool
listing_load (Listing *listing, const char *path)
{
  FILE *file = fopen (path, "rb");

  if (file == NULL)
    return false;

  char *text = NULL;
  size_t size = 0, capacity = 0;
  size_t read;

  do
    {
      if (capacity - size < 4096)
        {
          capacity = capacity * 2 + 8192;
          char *bigger = realloc (text, capacity);
          if (bigger == NULL || capacity > 32u * 1024 * 1024)
            {
              free (bigger != NULL ? bigger : text);
              fclose (file);
              return false;
            }
          text = bigger;
        }
      read = fread (text + size, 1, capacity - size - 1, file);
      size += read;
    }
  while (read > 0);

  fclose (file);
  text[size] = '\0';

  char directory[1024];
  snprintf (directory, sizeof directory, "%s", path);
  char *slash = strrchr (directory, '/');
  if (slash != NULL)
    *slash = '\0';

  bool parsed
      = listing_parse (listing, text, slash != NULL ? directory : NULL);
  free (text);
  return parsed;
}

void
listing_free (Listing *listing)
{
  free (listing->lines);
  memset (listing, 0, sizeof *listing);
}
