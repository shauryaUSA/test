import yaml
from jinja2 import Environment, FileSystemLoader

def main():
    # Load the YAML schema
    with open('schema.yaml', 'r') as f:
        schema = yaml.safe_load(f)

    # Set up the Jinja2 environment
    env = Environment(loader=FileSystemLoader('.'))

    # Generate Msgs.h
    template = env.get_template('Msgs.h.j2')
    with open('Msgs.h', 'w') as f:
        f.write(template.render(schema))

    # Generate Encoder.h
    template = env.get_template('Encoder.h.j2')
    with open('Encoder.h', 'w') as f:
        f.write(template.render(schema))

    # Generate Decoder.h
    template = env.get_template('Decoder.h.j2')
    with open('Decoder.h', 'w') as f:
        f.write(template.render(schema))

if __name__ == '__main__':
    main()
