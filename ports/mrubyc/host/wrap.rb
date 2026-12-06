# Statement tools for the test programs. A statement is the shortest run of top-level lines that parses on its own (Ripper).
#   ruby wrap.rb in.rb                  wrap each statement in begin/rescue: a failing one prints "!! L<line> <ExceptionClass>" and the program goes on
#   ruby wrap.rb --drop=3,9,12 in.rb    the source without the statements that start on those lines
#   ruby wrap.rb --only=3,9,12 in.rb    just those statements, one per line group, each preceded by a "# L<line>" comment
#   ruby wrap.rb --list in.rb           "<line>\t<first line of statement>" for every statement
require "ripper"
mode = :wrap; sel = []
args = ARGV.dup
args.delete_if { |a| if a =~ /\A--drop=(.*)/ then mode = :drop; sel = $1.split(",").map(&:to_i); true elsif a =~ /\A--only=(.*)/ then mode = :only; sel = $1.split(",").map(&:to_i); true elsif a == "--list" then mode = :list; true end }
lines = File.readlines(args[0])
out = []
i = 0
while i < lines.size
  if lines[i].strip.empty? || lines[i].strip.start_with?("#")
    out << lines[i] if mode == :wrap || mode == :drop; i += 1; next
  end
  j = i
  j += 1 until j >= lines.size || Ripper.sexp(lines[i..j].join)
  abort "#{args[0]}:#{i + 1}: no complete statement" if j >= lines.size
  body = lines[i..j].join; ln = i + 1
  case mode
  when :wrap then out << "begin\n#{body}rescue Exception => e\n  puts \"!! L#{ln} \" + e.class.to_s\nend\n"
  when :drop then out << body unless sel.include?(ln)
  when :only then out << "# L#{ln}\n" << body if sel.include?(ln)
  when :list then out << "#{ln}\t#{lines[i].strip}\n"
  end
  i = j + 1
end
puts out.join
